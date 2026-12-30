import QtQuick
import QtTest
import StreamingPreferences 1.0
import CompanionClient 1.0
import ComputerManager 1.0
import SystemStatus 1.0
import SystemProperties 1.0
import InputStatus 1.0
import WifiSetup 1.0
import PhoneUpload 1.0
import "../../../../app/gui/console"
import "../../../../app/gui/console/StreamProfiles.js" as Profiles
import "../../../../app/gui/console/BootTimeline.js" as Boot

// Le vrai ConsoleHome sur de faux modules Moonlight (stubs/) : les données des
// modèles arrivent dans l'accueil, la manette navigue, Y ouvre les options et les
// écrit dans les préférences, A lance le jeu (en direct, puis via le Companion).
//
//   XDG_CONFIG_HOME=$(mktemp -d) QT_QPA_PLATFORM=offscreen \
//       qmltestrunner-qt6 -import stubs -input tst_ConsoleHome.qml
Item {
    id: window
    width: Theme.canvasWidth; height: Theme.canvasHeight

    // ConsoleHome empile ses écrans de stream sur le `stackView` de main.qml.
    QtObject {
        id: stackView
        property int pushes: 0
        function push(item) { pushes++ }
    }
    // …et y affiche les erreurs de lancement de StreamSegue (vidé par ConsoleHome).
    QtObject {
        id: streamSegueErrorDialog
        property string text: ""
        property real opacity: 1
        property bool dim: true
        property int closed: 0
        signal aboutToShow()
        function close() { closed++; text = "" }
    }

    ConsoleHome { id: home; anchors.fill: parent; focus: true }

    TestCase {
        name: "ConsoleHome"
        when: windowShown

        // Les enfants d'un élément, et l'écran fermé dont il garde la place (Seat).
        function kids(from) {
            return from.guest && from.guest.parent !== from ? [from.guest] : Array.from(from.children)
        }
        // Premier élément, sous `from`, qui porte la propriété `property` (hors de la première
        // configuration, qui a ses propres listes, codes… : setup()).
        function find(from, property) {
            for (var c of kids(from)) {
                if (c.firstStep !== undefined && property !== "firstStep") continue
                if (c[property] !== undefined) return c
                var deeper = find(c, property)
                if (deeper) return deeper
            }
            return null
        }
        // Cherchés une fois (initTestCase), jamais par liaison : une liaison sur find() lit `children`
        // dans tout l'arbre, donc se réévaluait à chaque élément créé ou détruit (calques du thème
        // clair, délégués, deuxième ConsoleHome) : des milliers de parcours, et 5 à 7 Go de mémoire.
        property var screen
        // L'écran de lancement vit dans la fenêtre, au-dessus de ConsoleHome.
        property var launchScreen
        property var updateDialog
        property var sleepScreen
        property var curtain
        // Les panneaux latéraux de ConsoleHome (confirmation, menu Home), par leur titre.
        function findItem(match) {
            var found = null
            var walk = function(from) {
                for (var c of kids(from)) {
                    if (found) break
                    if (match(c)) found = c
                    else walk(c)
                }
            }
            walk(home)
            return found
        }
        // « Joueur 1 » seul, sans code ni compte Steam (la première configuration lui en donne).
        function profileReset() {
            var keep = home.profileList[0].id
            if (home.activeProfileInfo.id !== keep) home.switchProfile(keep)
            home.profileList.filter(function(p) { return p.id !== keep }).forEach(function(p) { home.removeProfile(p.id) })
            home.setProfilePin(keep, "")
            home.setProfileSteam(keep, "", "")
            home.renameProfile(keep, "Joueur 1")
            home.addingProfile = false
        }
        // Un choix du menu d'un profil, comme à la manette : le menu se referme d'abord (sinon il
        // resterait ouvert sous les tests suivants, et la manette y reviendrait).
        function profileMenuChoose(key) {
            var menu = findItem(function(c) { return c.actions !== undefined && c.opened && c.actions.some(function(a) { return a.key === key }) })
            if (!menu) { home.profileMenuChosen(key); return }
            menu.focusedButton = menu.actions.findIndex(function(a) { return a.key === key })
            menu.activate()
        }
        function dialog(title) {
            var found = null
            var walk = function(from) {
                for (var c of kids(from)) {
                    if (found) break
                    if (c.actions !== undefined && c.opened && c.title === title) found = c
                    else walk(c)
                }
            }
            walk(home)
            return found
        }

        function initTestCase() {
            var top = home.Window.window.contentItem
            find(top, "systemReady").finishNow()   // pas d'animation de démarrage
            Sounds.enabled = false
            screen = find(home, "ready")
            launchScreen = find(top, "errorTitle")
            updateDialog = find(top, "answered")
            sleepScreen = find(top, "asleep")
            curtain = find(top, "revealedAt")
            verify(screen && launchScreen && updateDialog && sleepScreen && curtain)
        }
        function init() {
            CompanionClient.paired = false
            CompanionClient.eventsConnected = false
            home.autoWakeDone = true                // pas de réveil d'office hors des tests qui le veulent
            home.closedGame = ""                    // un jeu quitté par le test d'avant ne compte plus pour fermé
            home.setupDone = true                   // premier démarrage : cf. test_9l
            home.addingProfile = false              // l'assistant d'un profil créé par un test d'avant suspend l'appairage
            home.forceActiveFocus()
            tryCompare(screen, "count", 10)
            tryCompare(launchScreen, "active", false, 2000)
            tryCompare(screen, "settled", true, 3000)   // accueil revenu (bibliothèque vidée par un test d'avant) : les bulles attendent son entrée
            screen.currentIndex = 0
        }

        function test_1_gamesAndHostReachTheHomeScreen() {
            verify(screen.ready)
            compare(screen.hostName, "Djinger")
            verify(screen.connected)
            compare(screen.title, "Minecraft")
            compare(screen.source, "Prism Launcher")
            compare(screen.lastPlayed, "Hier, 23:40")
            compare(screen.playtime, "412 h de jeu")
            verify(screen.backdrop.toString().endsWith("art/minecraft.jpg"))
            compare(screen.batteryPercent, 82)      // SystemStatus
            compare(screen.signalStrength, 4)
            compare(SystemStatus.probed, "Djinger") // le réseau vers le PC est sondé…
            compare(screen.latencyMs, 9)            // …et affiché
        }

        function test_2_padMovesBetweenGames() {
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
            compare(screen.title, "Elden Ring")
            compare(screen.source, "Steam")
            compare(screen.lastPlayed, "Il y a 2 jours")
            keyClick(Qt.Key_Left)
            compare(screen.currentIndex, 0)
        }

        // Une ligne de l'onglet Flux par sa clé, et la manette jusqu'à elle.
        function fluxRow(key) { return home.optionTabs[0].rows.find(function(r) { return r.key === key }) }
        function goTo(key) {
            var sheet = screen.options
            var target = sheet.rows.findIndex(function(r) { return r.key === key })
            for (var i = 0; i < 20 && sheet.current !== target; i++)
                keyClick(sheet.current < target ? Qt.Key_Down : Qt.Key_Up)
            compare(sheet.rows[sheet.current].key, key)
        }

        function test_3_optionsWriteMoonlightPreferences() {
            var p = StreamingPreferences, sheet = screen.options
            p.width = 1920; p.height = 1080; p.fps = 60
            p.autoAdjustBitrate = true; p.bitrateKbps = 30000    // profil du premier démarrage
            home.refreshOptions()
            var shown = function(key) { var r = fluxRow(key); return r.options[r.index] }
            var hidden = function(key) { return sheet.list.isHidden(sheet.rows.indexOf(fluxRow(key))) }

            keyClick(Qt.Key_Hangup)                 // bouton Y
            verify(sheet.opened)
            compare(sheet.rows[0].label, "Profil")  // en tête : le profil de flux, Équilibré par défaut…
            compare(shown("streamProfile"), "Équilibré")
            compare(shown("advanced"), "Désactivé") // …et l'essentiel seulement
            verify(hidden("res") && hidden("profile") && hidden("hdr"))
            keyClick(Qt.Key_Down)                   // « Réglages avancés »…
            compare(sheet.rows[sheet.current].key, "advanced")
            keyClick(Qt.Key_Down)                   // …puis « Oublier ce PC » : les lignes repliées sont sautées
            compare(sheet.rows[sheet.current].key, "forget")
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Return)                 // A : les réglages avancés
            compare(shown("advanced"), "Activé")
            verify(!hidden("res") && !hidden("hdr"))
            compare(fluxRow("profile").label, "Minecraft")   // dont les réglages du jeu sélectionné
            compare(shown("profile"), "Réglages communs")
            verify(fluxRow("res").auto)             // le profil choisit la définition (grisée)…
            verify(hidden("rateAuto"))              // …et le débit
            goTo("streamProfile")                   // le profil, jusqu'à Manuel : les réglages tels quels
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Right); keyClick(Qt.Key_Right)
            compare(shown("streamProfile"), "Manuel")
            verify(!fluxRow("res").auto)
            compare(shown("res"), "1080p")
            verify(!hidden("rateAuto"))
            compare(shown("rateAuto"), "Désactivé") // 30 Mb/s n'est pas la valeur automatique…
            compare(fluxRow("rate").value, 30)      // …le curseur la montre telle quelle

            goTo("res")
            keyClick(Qt.Key_Left)                   // résolution précédente
            verify(p.width !== 1920 || p.height !== 1080)
            compare(p.bitrateKbps, 30000)           // débit fixe : inchangé
            keyClick(Qt.Key_Right)
            compare(p.width, 1920)
            compare(screen.currentIndex, 0)         // les flèches ne touchent pas à la liste des jeux

            goTo("fps"); keyClick(Qt.Key_Right)     // images par seconde : 60 → 90
            compare(p.fps, 90)
            keyClick(Qt.Key_Left)
            compare(p.fps, 60)

            goTo("rate")                            // le curseur du débit : un cran, en débit fixe
            var before = fluxRow("rate").value      // (30 Mb/s est la valeur automatique à 90 i/s : le débit a pu le devenir)
            keyClick(Qt.Key_Right)
            compare(p.bitrateKbps, (before + 1) * 1000)
            verify(!p.autoAdjustBitrate)
            compare(shown("rateAuto"), "Désactivé")
            goTo("rateAuto"); keyClick(Qt.Key_Right)            // « Débit automatique » (après l'étirement du pouce)
            tryVerify(function() { return p.autoAdjustBitrate }, 500)
            compare(p.bitrateKbps, p.getDefaultBitrate(1920, 1080, 60, false))
            verify(fluxRow("rate").auto)            // le curseur montre la valeur automatique, grisée
            goTo("fps"); keyClick(Qt.Key_Right)     // 90 images par seconde : le débit automatique suit
            compare(p.bitrateKbps, p.getDefaultBitrate(1920, 1080, 90, false))
            keyClick(Qt.Key_Left)
            goTo("rate")                            // pousser le curseur repasse en débit fixe, depuis l'automatique
            var auto = fluxRow("rate").value
            keyClick(Qt.Key_Left)
            verify(!p.autoAdjustBitrate)
            compare(p.bitrateKbps, (auto - 1) * 1000)
            compare(shown("rateAuto"), "Désactivé")

            goTo("codec"); keyClick(Qt.Key_Return)  // codec : A passe au suivant
            compare(p.videoCodecConfig, p.VCC_FORCE_H264)
            keyClick(Qt.Key_Left)
            compare(p.videoCodecConfig, p.VCC_AUTO)
            goTo("hdr"); keyClick(Qt.Key_Return)    // HDR
            verify(p.enableHdr)
            keyClick(Qt.Key_Return)
            verify(!p.enableHdr)
            verify(p.saves > 0)

            keyClick(Qt.Key_Escape)                 // bouton B
            verify(!sheet.opened)
            keyClick(Qt.Key_Right)                  // le focus est revenu à l'étagère
            compare(screen.currentIndex, 1)
        }

        // A maintenu jusqu'au bout (action destructive) : remplissage, rebond, puis l'action.
        function holdA() {
            keyPress(Qt.Key_Return)
            wait(Theme.holdDuration + Theme.springBouncy.duration + 200)
            keyRelease(Qt.Key_Return)
        }

        // « Oublier ce PC » se maintient : un appui bref ne fait rien, un maintien lâché trop
        // tôt se vide (l'oubli lui-même : test_9z, en dernier).
        function test_4_forgettingThePcIsHeld() {
            keyClick(Qt.Key_Hangup)
            for (var i = 0; i < screen.optionRows.length; i++) keyClick(Qt.Key_Down)   // jusqu'à « Oublier ce PC »
            keyClick(Qt.Key_Return)
            compare(home.computerModel.count, 1)    // appui bref : rien
            var fill = find(screen.options, "holding")
            keyPress(Qt.Key_Return)
            tryVerify(function() { return fill.progress > 0.3 }, Theme.holdDuration)
            keyRelease(Qt.Key_Return)               // lâché trop tôt : il se vide
            tryCompare(fill, "progress", 0, Theme.holdDrain + 300)
            compare(home.computerModel.count, 1)
            keyClick(Qt.Key_Escape)
        }

        function test_5_directLaunch() {
            var before = stackView.pushes
            ignoreWarning(/.*/)                     // StreamSegue.qml n'existe pas dans le harnais
            keyClick(Qt.Key_Return)                 // bouton A
            verify(screen.pressed)
            compare(stackView.pushes, before)       // le flux attend l'ouverture de l'écran de lancement
            tryCompare(launchScreen, "active", true, 1000)
            verify(screen.launching)
            compare(launchScreen.origin, screen.activeThumbRect)   // l'écran part de la jaquette du jeu…
            verify(launchScreen.thumbnail.toString().endsWith("art/minecraft.jpg"))
            compare(launchScreen.title, "Minecraft")
            tryCompare(launchScreen, "grow", 1, 2000)   // …et finit en plein écran
            compare(launchScreen.steps, ["Lancement de Minecraft…", "Connexion au flux vidéo…"])
            keyClick(Qt.Key_Right)                  // la manette n'agit plus sur l'accueil
            compare(screen.currentIndex, 0)

            tryCompare(stackView, "pushes", before + 1, 3000)
            compare(launchScreen.step, 1)
            verify(launchScreen.frozen)             // immobile tant que Moonlight prépare son décodeur
            var session = home.appModel.lastSession
            session.stageStarting("RTSP handshake")
            verify(!launchScreen.frozen)

            compare(InputStatus.streamMenu, ["Minecraft", SystemStatus.powerActions, "xbox"])   // le menu en jeu
            verify(!CompanionClient.streamActive)
            CompanionClient.paired = true
            CompanionClient.hostAddress = SystemStatus.hostAddress(ComputerManager, home.activeHostName)
            session.connectionStarted()             // le flux est à l'écran
            verify(CompanionClient.streamActive)    // le micro part vers le PC, même sans jeu du Companion
            verify(!launchScreen.active)
            verify(curtain.covering)                // le rideau CocoOS couvre l'accueil, caché
            verify(curtain.revealed)                // l'image du jeu, sous la fenêtre du flux
            compare(curtain.origin, screen.activeThumbRect)   // elle y retournera
            verify(screen.launching)
            session.sessionFinished(0)              // fin du jeu
            verify(!CompanionClient.streamActive)
            verify(screen.launching)                // (sous le rideau)
            verify(!screen.pressed)
            home.returnedHome()                     // (StreamSegue dépilé)
            tryCompare(curtain, "covering", false, 3000)   // fin sans action du menu en jeu : il se lève…
            verify(!screen.launching)               // …et l'accueil revient (MotionQuitter)
            tryCompare(curtain, "active", false, 3000)
        }

        function test_5a_microRequiresMatchingLocalStream() {
            var session = Qt.createQmlObject('import QtQuick; QtObject { signal sessionFinished(int result) }', home)
            var address = SystemStatus.hostAddress(ComputerManager, home.activeHostName)
            CompanionClient.paired = true
            CompanionClient.hostName = "Autre PC"
            CompanionClient.hostAddress = "192.0.2.42"
            home.micDuringStream(session, home.activeHostName, address)
            verify(!CompanionClient.streamActive)   // Companion d'un autre PC : rien ne part
            CompanionClient.hostAddress = address
            home.micDuringStream(session, home.activeHostName, address)
            verify(CompanionClient.streamActive)    // Virtual Display utilise le même chemin
            session.sessionFinished(0)
            verify(!CompanionClient.streamActive)
            CompanionClient.hostName = home.activeHostName.toUpperCase()
            CompanionClient.hostAddress = "100.64.0.7"   // même PC joint par Tailscale
            home.micDuringStream(session, home.activeHostName, address)
            verify(CompanionClient.streamActive)
            session.sessionFinished(0)
            CompanionClient.hostName = "Djinger"
            CompanionClient.hostAddress = ""
            session.destroy()
        }

        function test_5b_ambiguousCompanionNames() {
            CompanionClient.extraGames = [{ id: "duplicate", name: "Minecraft", isInstalled: true, homonym: true }]
            home.refreshCompanionGames()
            compare(home.companionGames["minecraft"], null)
            compare(CompanionClient.gameIdForName("Minecraft"), "")
            CompanionClient.extraGames = []
            home.refreshCompanionGames()
        }

        // Le flux ne démarre pas : l'écran de lancement le dit, à la place du dialog d'origine,
        // et A relance le même jeu (MotionEchec).
        function test_5c_streamFailureAndRetry() {
            var before = stackView.pushes
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            tryCompare(stackView, "pushes", before + 1, 3000)
            var session = home.appModel.lastSession
            session.stageFailed("RTSP handshake", 10060, "")
            streamSegueErrorDialog.text = "Starting RTSP handshake failed: Error 10060"   // (StreamSegue)
            session.sessionFinished(0)
            verify(launchScreen.active)
            compare(launchScreen.errorTitle, "Le lancement a échoué")
            compare(launchScreen.error, "La connexion au flux a échoué (RTSP handshake, erreur 10060).")
            compare(streamSegueErrorDialog.text, "")    // pas de dialog « bureau »
            verify(!launchScreen.canWake)               // le PC répond : rien à réveiller
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // A : Réessayer
            compare(launchScreen.error, "")
            tryCompare(stackView, "pushes", before + 2, 3000)
            home.appModel.lastSession.stageFailed("RTSP handshake", 10060, "")
            home.appModel.lastSession.sessionFinished(0)
            verify(launchScreen.error !== "")
            keyClick(Qt.Key_Escape)                     // B : Annuler
            verify(!screen.launching)
            tryCompare(launchScreen, "active", false, 3000)
        }

        // Au retour de StreamSegue (pile dépilée), l'écran d'échec reste, et garde la manette.
        function test_5c2_failureStaysAfterTheReturn() {
            var before = stackView.pushes
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            tryCompare(stackView, "pushes", before + 1, 3000)
            home.appModel.lastSession.stageFailed("RTSP handshake", 10060, "")
            home.appModel.lastSession.sessionFinished(0)
            home.returnedHome()
            verify(launchScreen.covering)
            verify(launchScreen.failed)
            verify(launchScreen.activeFocus)            // A et B vont à l'écran, pas à l'accueil
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 3000)
        }

        // Une erreur que StreamSegue montrerait sans passer par la session (décodeur refusé) :
        // le dialogue « bureau » n'apparaît pas, notre écran la dit.
        function test_5c3_upstreamDialogIsNeverShown() {
            var closed = streamSegueErrorDialog.closed
            streamSegueErrorDialog.text = "Unable to initialize video decoder."
            streamSegueErrorDialog.aboutToShow()
            compare(streamSegueErrorDialog.opacity, 0)
            verify(!streamSegueErrorDialog.dim)
            tryCompare(streamSegueErrorDialog, "closed", closed + 1)
            verify(launchScreen.covering)
            compare(launchScreen.error, "Unable to initialize video decoder.")
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 3000)
        }

        // Aucun décodeur sur la console, même logiciel : on dit quoi faire.
        function test_5c3b_noVideoDecoderAtAll() {
            SystemProperties.maximumResolution = Qt.size(-1, -1)
            streamSegueErrorDialog.text = "Unable to initialize video decoder."
            streamSegueErrorDialog.aboutToShow()
            SystemProperties.maximumResolution = Qt.size(0, 0)
            compare(launchScreen.error, "Cette console n'a aucun décodeur vidéo.\nInstallez FFmpeg avec le H.264, puis relancez CocoOS.")
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 3000)
        }

        // Un flux lancé puis perdu en pleine partie (ce que font Session puis StreamSegue).
        function loseStream() {
            var session = home.appModel.lastSession
            session.connectionStarted()
            session.displayLaunchError("Connection terminated")
            session.sessionFinished(0)
            home.returnedHome()
        }

        // Coupure en pleine partie : pas de dialogue, l'écran de lancement relance le même jeu.
        function test_5c4_lostStreamReconnects() {
            var before = stackView.pushes, resyncs = CompanionClient.resyncs
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            tryCompare(stackView, "pushes", before + 1, 3000)
            verify(!InputStatus.streamMenuInfo.restored)
            InputStatus.feedbacks = []
            loseStream()
            verify(InputStatus.feedbacks.indexOf("launch_ready") >= 0)      // premier départ : « prêt », d'ici
            compare(CompanionClient.resyncs, resyncs + 1)   // la liaison avec le Companion est rouverte avant la relance
            verify(launchScreen.covering)
            verify(!launchScreen.failed)
            verify(launchScreen.activeFocus)
            compare(launchScreen.steps, ["Reconnexion à Djinger…"])
            compare(streamSegueErrorDialog.text, "")
            tryCompare(stackView, "pushes", before + 2, Theme.reconnectDelay + 2000)
            verify(InputStatus.streamMenuInfo.restored)             // « Stream rétabli » : joué dans le flux…
            InputStatus.feedbacks = []
            home.appModel.lastSession.connectionStarted()           // revenu
            compare(InputStatus.feedbacks.indexOf("launch_ready"), -1)      // …et pas « prêt » en plus
            verify(!launchScreen.active || launchScreen.leaving)
            home.appModel.lastSession.sessionFinished(0)            // puis fin voulue
            home.returnedHome()
            compare(home.reconnectTries, 0)
        }

        // PC toujours injoignable : on attend, puis « Connexion perdue » et A Réessayer.
        function test_5c5_reconnectGivesUp() {
            var pc = home.computerModel, before = stackView.pushes
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            tryCompare(stackView, "pushes", before + 1, 3000)
            pc.setProperty(0, "wakeable", false)
            pc.setProperty(0, "online", false)
            loseStream()
            tryCompare(curtain, "covering", false, 3000)             // le rideau levé…
            verify(launchScreen.activeFocus)                         // …la manette reste ici
            home.reconnectTries = Theme.reconnectTries               // (la dernière tentative)
            tryCompare(launchScreen, "errorTitle", "Connexion perdue", Theme.reconnectDelay + 2000)
            compare(stackView.pushes, before + 1)                    // aucune session vers un PC absent
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 3000)
            pc.setProperty(0, "wakeable", true)
            pc.setProperty(0, "online", true)
        }

        // B pendant l'attente : on rentre à l'accueil, plus aucune tentative.
        function test_5c6_reconnectCancelled() {
            var before = stackView.pushes
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            tryCompare(stackView, "pushes", before + 1, 3000)
            loseStream()
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 3000)
            wait(Theme.reconnectDelay + 500)
            compare(stackView.pushes, before + 1)
        }

        // « Native » = la dalle, pas Screen × devicePixelRatio (faux sous un bureau à l'échelle).
        function test_5c7_nativeResolutionIsThePanel() {
            SystemProperties.panel = Qt.rect(0, 0, 2560, 1600)
            var context = home.profileContext()
            compare([context.width, context.height], [2560, 1600])
            SystemProperties.panel = Qt.rect(0, 0, 0, 0)
        }

        // L'avertissement texte de Moonlight doublerait la bannière « Réseau instable ».
        function test_5c9_noDuplicateNetworkWarning() {
            verify(!StreamingPreferences.connectionWarnings)
        }

        // En bas des réglages : la place sur le PC (là où les jeux s'installent), pas sur la console.
        function test_5c91_settingsShowTheHostStorage() {
            var asked = CompanionClient.storageRequests
            var settings = find(home, "deviceInfo")
            CompanionClient.paired = true
            home.openSettings("")
            compare(CompanionClient.storageRequests, asked + 1)
            tryVerify(function() { return settings.deviceInfo.indexOf("PC : ") >= 0 }, 2000)
            verify(settings.deviceInfo.indexOf("812") >= 0, settings.deviceInfo)
            settings.close()
            tryCompare(settings, "opened", false)
        }

        // PC pas encore trouvé (état inconnu), sans réveil possible : « Connexion à … », « Nouvelle
        // tentative… », puis « … ne répond pas » ; s'il revient pendant l'attente, le lancement reprend.
        function test_5d_unreachablePc() {
            var pc = home.computerModel, before = stackView.pushes
            pc.setProperty(0, "wakeable", false)
            pc.setProperty(0, "statusUnknown", true)
            pc.setProperty(0, "online", false)
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            compare(launchScreen.steps, ["Connexion à Djinger…", "Nouvelle tentative…"])
            tryCompare(launchScreen, "step", 1, Theme.reachRetry + 500)
            tryCompare(launchScreen, "errorTitle", "Djinger ne répond pas", Theme.reachRetry + 500)
            verify(!launchScreen.canWake)
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // Réessayer…
            compare(launchScreen.error, "")
            compare(launchScreen.step, 0)
            pc.setProperty(0, "statusUnknown", false)
            pc.setProperty(0, "online", true)                    // …et le PC répond
            tryCompare(stackView, "pushes", before + 1, 3000)
            home.appModel.lastSession.sessionFinished(0)
            tryCompare(launchScreen, "active", false, 3000)
            pc.setProperty(0, "wakeable", true)
            pc.setProperty(0, "online", false)
            pc.setProperty(0, "online", true)
        }

        // Fin du flux : la fenêtre de l'accueil réapparaît noire, avec le logo.
        function test_5b_curtainLogoWhenTheWindowReturns() {
            var win = home.Window.window
            curtain.cover()
            verify(!curtain.revealed)
            win.visible = false                     // pendant le flux
            win.visible = true                      // fin du flux
            verify(curtain.revealed && !curtain.waiting)
            compare(curtain.status, "")
            curtain.dismiss()
            tryCompare(curtain, "covering", false, 3000)   // après son temps minimal
            tryCompare(curtain, "active", false, 3000)
            win.requestActivate()
        }

        // PC hors ligne (EtatHorsLigne) : sans réveil possible, l'accueil le dit et A refuse ; en
        // veille, A lance le jeu ; après un réveil manqué, A le réveille depuis l'accueil
        // (MotionReveilPC : « Réveil de … », puis « … est en ligne »).
        function test_5e_offlineAndWake() {
            var pc = home.computerModel, wakes = pc.wakes
            pc.setProperty(0, "wakeable", false)
            pc.setProperty(0, "online", false)
            tryCompare(screen, "hostOffline", true, 1000)
            compare(screen.hostState, "offline")
            keyClick(Qt.Key_Return)                     // A : rien à réveiller
            wait(300)
            verify(!launchScreen.active)
            compare(pc.wakes, wakes)

            pc.setProperty(0, "wakeable", true)
            pc.setProperty(0, "online", true)
            pc.setProperty(0, "online", false)
            compare(screen.hostState, "asleep")         // réveillable : en veille, le carrousel reste
            verify(!screen.hostOffline)
            home.wakeFailed = true                      // (un réveil d'office est resté sans réponse)
            verify(screen.hostOffline)
            keyClick(Qt.Key_Return)                     // A : Réveiller le PC
            compare(pc.wakes, wakes + 1)
            compare(screen.hostState, "waking")
            verify(screen.waking)                       // « Réveil du PC… » sur le bouton Jouer
            verify(!screen.hostOffline)
            verify(!launchScreen.active)
            pc.setProperty(0, "online", true)
            compare(screen.hostState, "online")         // « Djinger est en ligne »…
            tryCompare(screen, "hostState", "", Theme.hostOnlineShow + 500)   // …puis la pastille habituelle
            verify(!screen.waking)
        }

        // Choix du PC (ChoixPC) : la pastille du PC (haut, puis A), les PC appairés ; A bascule
        // sur un PC endormi (retenu dans la conf) et le réveille.
        function test_5f_hostPicker() {
            var pc = home.computerModel, wakes = pc.wakes
            pc.append({ uuid: "uuid-Bureau", name: "Bureau", online: false, paired: true, statusUnknown: false, wakeable: true })
            var picker = null
            keyClick(Qt.Key_Up)                         // la barre haute…
            var bar = screen.statusBar
            while (bar.selected !== "host") keyClick(Qt.Key_Left)   // …jusqu'à la pastille du PC
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            picker = find(home.Window.window.contentItem, "hosts")
            verify(picker.opened)
            verify(bar.hostRing && screen.menuShown)
            compare(picker.hosts.length, 2)
            compare([picker.hosts[0].name, picker.hosts[0].state, picker.hosts[0].current], ["Djinger", "connected", true])
            compare([picker.hosts[1].name, picker.hosts[1].state, picker.hosts[1].detail], ["Bureau", "asleep", "En veille"])
            compare(picker.current, 0)
            keyClick(Qt.Key_Down)
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // A : Basculer sur Bureau
            verify(!picker.opened)
            verify(!bar.hostRing)
            compare(home.activeHostName, "Bureau")
            compare(home.preferredHost, "Bureau")
            compare(pc.wakes, wakes + 1)                // endormi : on le réveille
            compare(screen.hostState, "waking")
            verify(bar.activeFocus)                     // la manette revient à la pastille…
            keyClick(Qt.Key_Down)                       // …bas : au carrousel
            bar.selected = "battery"                    // (la barre retient sa dernière icône)

            home.waking = false
            home.preferredHost = ""
            pc.remove(1)
            home.pickActiveComputer()
            compare(home.activeHostName, "Djinger")
            tryCompare(screen, "count", 10)
        }

        // Touches de volume (MotionHud) : ±5 %, la capsule paraît en haut ; en butée, le volume ne
        // bouge plus ; sa place se règle dans Réglages › Écran et son.
        function test_5g_volumeKeys() {
            var hud = find(home, "bumpRight")
            SystemStatus.volume = 72
            home.volumeKey(1)
            compare(SystemStatus.volume, 75)
            verify(hud.shown && hud.expanded)
            compare(hud.position, "left")
            home.volumeKey(-1)
            home.volumeKey(-1)
            compare(SystemStatus.volume, 65)
            SystemStatus.volume = 100
            home.volumeKey(1)
            compare(SystemStatus.volume, 100)           // en butée
            tryCompare(hud, "bump", 0, 1500)
            home.applySetting("volumeHud", 2)           // à droite
            compare(hud.position, "right")
            tryCompare(hud, "shown", false, Theme.hudHold + Theme.hudLinger + 800)
            home.applySetting("volumeHud", 0)
            SystemStatus.volume = 75
        }

        // Batterie très faible (5 %, sur batterie) : l'île le dit (veille dans 2 min) ; branchée, plus rien.
        function test_5h_criticalBattery() {
            SystemStatus.batteryPercent = 4
            verify(home.batteryCritical)
            tryVerify(function() { return screen.notification && screen.notification.title === "Batterie très faible · 4 %" }, 1000)
            compare(screen.notification.text, "Mise en veille dans 2 min")
            SystemStatus.charging = true
            verify(!home.batteryCritical)
            SystemStatus.charging = false
            SystemStatus.batteryPercent = 82
            screen.dismissNotification()
        }

        // Veille (MotionVeille) : l'accueil s'efface, la veille du système suit ; au réveil, il
        // revient (style « réveil »). Sans veille du système, une touche le réveille.
        function test_5i_sleepAndWake() {
            SystemStatus.lastPower = ""
            home.powerAction("suspend")
            verify(screen.napping)
            tryVerify(function() { return home.sleeping && screen.launching }, 1000)
            tryCompare(SystemStatus, "lastPower", "suspend", Theme.sleepAfter + 500)
            SystemStatus.resumed()
            verify(!screen.napping && !screen.launching)
            compare(screen.returnStyle, "wake")
            keyClick(Qt.Key_Right)                        // la manette est à l'accueil
            compare(screen.currentIndex, 1)
            // (la veille n'a pas eu lieu : une touche réveille, une fois l'animation passée)
            home.powerAction("suspend")
            // (le minuteur suit les images de l'interface : en fin de longue série, il tarde)
            tryVerify(function() { InputStatus.activity(); return !screen.napping }, Theme.sleepAfter + 3000)
        }

        // Extinction avec un jeu ouvert sur le PC (Companion) : la console propose de le fermer aussi.
        function test_5i3_powerOffOffersToCloseTheGame() {
            var apps = home.appModel
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            apps.runningAppId = 101; apps.runningName = "Elden Ring"
            var quits = CompanionClient.companionQuits
            home.powerAction("poweroff")
            var d = dialog("Éteindre la console")
            verify(d)
            compare(d.actions[0].key, "close")
            d.activate()
            compare(CompanionClient.companionQuits, quits + 1)
            tryCompare(home, "shutdownAction", "poweroff", 1000)
            home.cancelShutdown()
            home.shutdownAction = ""
            apps.runningAppId = 0; apps.runningName = ""
            CompanionClient.paired = false; CompanionClient.eventsConnected = false
        }

        // Le relais d'alimentation (PowerRelay) : `sent`, ce qui lui est demandé ; `relayOk`, `relayOn`, ses réponses.
        property var sent: []
        property bool relayOk: true
        property bool relayOn: false
        function fakeRelay(info) {
            sent = []; relayOk = true; relayOn = false
            home.powerRelay.send = function(method, address, path, done) {
                sent.push(method + " " + address + path)
                done(relayOk, JSON.stringify({ machines: [ { name: "PC", status: relayOn ? "ON" : "OFF" } ] }))
            }
            home.saveRelay(info)
        }

        // Réglages › PC et streaming › Relais : l'adresse suffit s'il ne connaît qu'une machine ; vide, il est retiré.
        function test_5i4_relaySetup() {
            fakeRelay({})
            verify(!home.relayActive)
            home.setRelayAddress("http://DietPi/")
            verify(home.relayActive && !home.canPowerOffPc)     // pas encore vu rallumer le PC
            compare(home.relayInfo, { address: "dietpi", machine: "PC", host: "Djinger", proven: false })
            relayOk = false
            home.setRelayAddress("ailleurs")
            compare(home.relayInfo.address, "dietpi")           // personne là-bas : l'ancien reste
            home.openSettings("pc")                             // …et les Réglages, qui couvrent l'accueil, le disent
            home.setRelayAddress("ailleurs")
            var note = home.settingsPages.find(function(p) { return p.key === "pc" }).rows.find(function(r) { return r.key === "relay" }).footnote
            compare(note, "Aucun relais ne répond à cette adresse.")
            find(home, "contentFocused").close()
            home.setRelayAddress("")
            verify(!home.relayActive)
        }

        // Steam déconnecté sur le PC : dit une fois, l'accueil au repos ; la ligne des Réglages reste et ouvre
        // la connexion sur le PC. Reconnecté puis perdu de nouveau : redit.
        function test_5i6_storeToReconnect() {
            home.openSettings("pc")
            CompanionClient.reconnect = ["Steam"]
            var row = function() {
                return home.settingsPages.find(function(p) { return p.key === "pc" }).rows.find(function(r) { return r.key === "reconnect:Steam" })
            }
            verify(row() !== undefined && row().action)
            wait(50)
            compare(toastSaid().indexOf("reconnecter"), -1)           // les Réglages couvrent l'accueil : la bulle attend
            var fetches = CompanionClient.libraryFetches, connects = CompanionClient.libraryConnects.length
            home.settingAction("reconnect:Steam")
            compare(CompanionClient.libraryFetches, fetches + 1)
            CompanionClient.libraries([ { pluginId: "gog", name: "GOG" }, { pluginId: "steam-id", name: "Steam" } ], true)
            compare(CompanionClient.libraryConnects.slice(connects), ["steam-id"])
            CompanionClient.libraryConnect("steam-id", true)
            compare(row().sub, "Connexion ouverte sur l'écran de Djinger")
            home.settingAction("reconnect:Steam")
            CompanionClient.libraries([], false)                // PC muet
            compare(row().sub, "Le PC n'a pas pu ouvrir la connexion.")
            compare(CompanionClient.libraryConnects.length, connects + 1)
            find(home, "contentFocused").close()
            tryVerify(function() { return toastSaid().indexOf("Steam à reconnecter") === 0 }, 3000)
            toast().shown = false
            CompanionClient.reconnect = ["Steam"]               // bibliothèque relue, même liste
            wait(100)
            compare(toastSaid(), "")
            CompanionClient.reconnect = []
            home.refreshSettings()
            compare(row(), undefined)
            CompanionClient.reconnect = ["Steam"]
            tryVerify(function() { return toastSaid().indexOf("Steam à reconnecter") === 0 }, 3000)
            toast().shown = false
            CompanionClient.reconnect = []
        }

        // Versions incompatibles : dit lequel mettre à jour, dans les Réglages et à la place du code d'appairage.
        function test_5i8_tooOld() {
            var row = function() {
                return home.settingsPages.find(function(p) { return p.key === "pc" }).rows.find(function(r) { return r.key === "tooold" })
            }
            home.openSettings("pc")
            compare(row(), undefined)
            CompanionClient.tooOld = "host"
            verify(row().sub.indexOf("HostCompanion est trop ancien sur Djinger") === 0 && row().inert)
            compare(home.pcSilentText, row().sub)
            CompanionClient.tooOld = "console"
            verify(row().sub.indexOf("Cette console est trop ancienne pour Djinger") === 0)
            CompanionClient.tooOld = ""
            compare(row(), undefined)
            find(home, "contentFocused").close()
        }

        // Le nom de la console : celui de la machine, puis le sien ; le PC le reçoit, et le nom vide rend celui de la machine.
        function test_5i8b_consoleName() {
            compare(home.consoleName, "Console de Coco")
            home.openSettings("general")
            home.settingAction("name")
            var keyboard = find(home, "masked")
            verify(keyboard.opened)
            keyboard.accepted("  Console du salon  ")
            compare(home.consoleName, "Console du salon")
            compare(CompanionClient.consoleName, "Console du salon")
            var row = home.settingsPages.find(function(p) { return p.key === "general" }).rows.find(function(r) { return r.key === "name" })
            compare(row.value, "Console du salon")
            home.renameConsole("   ")
            compare(CompanionClient.consoleName, "Console de Coco")
            keyboard.cancel()
            find(home, "contentFocused").close()
        }

        // Rapport de dépannage : demandé une fois, puis son code QR, sans la saisie à la manette des clés ; B le referme.
        function test_5i9_report() {
            var row = function() {
                return home.settingsPages.find(function(p) { return p.key === "general" }).rows.find(function(r) { return r.key === "report" })
            }
            home.openSettings("general")
            var asked = CompanionClient.reports
            home.settingAction("report")
            home.settingAction("report")                        // double appui
            compare(CompanionClient.reports, asked + 1)
            verify(!row().action)
            CompanionClient.reportReady("/x/rapport.txt")
            verify(row().action)
            compare(PhoneUpload.offered, "/x/rapport.txt")
            var phone = find(home, "typeable")
            verify(phone.opened && !phone.typeable)
            keyClick(Qt.Key_Escape)
            verify(!phone.opened && phone.typeable)
            compare(PhoneUpload.url, "")
            home.settingAction("report")
            CompanionClient.reportReady("")                     // disque plein
            verify(!phone.opened)
            tryVerify(function() { return toastSaid().indexOf("Le rapport n'a pas pu") === 0 }, 3000)
            toast().shown = false
            find(home, "contentFocused").close()
        }

        // Mise à jour du PC : dite une fois par version, lancée depuis les Réglages, finie quand le PC revient à jour.
        function test_5i7_hostUpdate() {
            var row = function() {
                return home.settingsPages.find(function(p) { return p.key === "pc" }).rows.find(function(r) { return r.key === "hostupdate" })
            }
            var update = function(state, current) { CompanionClient.hostUpdate = { current: current, available: state === "current" ? null : "0.3.0", notes: "", automatic: true, state: state } }
            update("unmanaged", "1.0.0")                       // PC déployé autrement : rien à proposer
            home.openSettings("pc")
            compare(row(), undefined)
            update("available", "0.2.0")
            verify(row().action)
            compare(row().value, "0.3.0")
            var asks = CompanionClient.hostUpdates
            home.settingAction("hostupdate")
            home.settingAction("hostupdate")                    // double appui
            compare(CompanionClient.hostUpdates, asks + 1)
            verify(!row().action)
            CompanionClient.hostUpdateRefused("SESSION_ACTIVE")
            compare(row().sub, "Un jeu est ouvert sur le PC. Fermez-le, puis réessayez.")
            find(home, "contentFocused").close()
            tryVerify(function() { return toastSaid().indexOf("Mise à jour disponible pour Djinger") === 0 }, 3000)
            toast().shown = false
            update("available", "0.2.0")
            wait(100)
            compare(toastSaid(), "")                            // déjà dit
            home.settingAction("hostupdate")
            update("installing", "0.2.0")
            verify(home.hostUpdateRow.length === 1 && !home.hostUpdateRow[0].action)
            update("current", "0.3.0")                          // le PC est revenu
            compare(home.hostUpdateRow.length, 0)
            tryCompare(toast(), "shown", true, 3000)
            compare(toastSaid(), "Djinger est à jour")
            toast().shown = false
            CompanionClient.hostUpdate = {}
        }

        // PC éteint : le relais l'allume, même sans adresse MAC connue. Vu éteint puis en ligne, il est éprouvé.
        function test_5i5_relayWakesThePc() {
            var pc = home.computerModel, wakes = pc.wakes
            fakeRelay({ address: "dietpi", machine: "PC", host: "Djinger" })
            pc.setProperty(0, "wakeable", false)
            pc.setProperty(0, "online", false)
            compare(screen.hostState, "asleep")
            relayOn = true                                      // le PC tourne (réseau lent) : ne prouve rien
            home.wakeHost(true)
            compare(sent, ["POST dietpi/wake/PC", "GET dietpi/api/status"])
            compare(pc.wakes, wakes)                            // rien de la console : le relais suffit
            pc.setProperty(0, "online", true)
            verify(!home.relayInfo.proven)
            relayOn = false
            pc.setProperty(0, "online", false)
            home.wakeHost(true)
            pc.setProperty(0, "online", true)
            verify(home.relayInfo.proven && home.canPowerOffPc)

            relayOk = false                                     // relais muet : la console envoie son paquet
            pc.setProperty(0, "online", false)
            home.wakeHost(true)
            compare(pc.wakes, wakes + 1)
            home.saveRelay({})
            pc.setProperty(0, "wakeable", true)
            pc.setProperty(0, "online", true)
        }

        // Extinction : « Éteindre aussi le PC » si le relais est éprouvé ; jamais en premier choix.
        function test_5i6_powerOffThePcToo() {
            fakeRelay({ address: "dietpi", machine: "PC", host: "Djinger" })
            verify(!home.powerAsks("poweroff"))                 // pas éprouvé : rien n'est proposé
            home.saveRelay({ address: "dietpi", machine: "PC", host: "Djinger", proven: true })
            verify(!home.powerAsks("reboot"))
            home.powerAction("poweroff")
            var d = dialog("Éteindre la console")
            compare(d.actions.map(function(a) { return a.key }), ["keep", "pc"])
            relayOk = false                                     // le relais ne répond pas : la console reste allumée
            d.focusedButton = 1
            d.activate()
            compare(sent, ["POST dietpi/shutdown/PC"])
            wait(100)
            compare(home.shutdownAction, "")
            relayOk = true
            home.powerAction("poweroff")
            d.focusedButton = 1
            d.activate()
            tryCompare(home, "shutdownAction", "poweroff", 1000)
            home.cancelShutdown()
            home.shutdownAction = ""

            // Un jeu ouvert : il est fermé d'abord, le PC s'éteint ensuite.
            var apps = home.appModel
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            apps.runningAppId = 101; apps.runningName = "Elden Ring"
            sent = []
            home.powerAction("poweroff")
            compare(d.actions.map(function(a) { return a.key }), ["close", "keep", "pc"])
            var quits = CompanionClient.companionQuits
            d.focusedButton = 2
            d.activate()
            compare(CompanionClient.companionQuits, quits + 1)
            wait(100)
            compare(sent, [])                                   // le jeu se ferme encore
            CompanionClient.gameQuitDone(true)
            compare(sent, ["POST dietpi/shutdown/PC"])
            tryCompare(home, "shutdownAction", "poweroff", 1000)
            home.cancelShutdown()
            home.shutdownAction = ""
            apps.runningAppId = 0; apps.runningName = ""
            CompanionClient.paired = false; CompanionClient.eventsConnected = false
            home.saveRelay({})
        }

        // Reprise rapide : au réveil de la console, l'accueil se place sur le jeu qui tourne encore
        // sur le PC, même si son état n'arrive qu'après le réveil ; pas au-delà de companionWait.
        function test_5i2_wakeFocusesTheRunningGame() {
            var apps = home.appModel
            for (var i = 0; i < apps.count; i++) apps.setProperty(i, "running", false)
            screen.currentIndex = 2
            var tile = home.currentTile()
            screen.currentIndex = 0
            apps.setProperty(tile.appIndex, "running", true)
            SystemStatus.resumed()                        // déjà connu au réveil
            tryCompare(screen, "currentIndex", 2, 500)
            verify(screen.running)                        // « Reprendre la partie »
            apps.setProperty(tile.appIndex, "running", false)
            screen.currentIndex = 0
            SystemStatus.resumed()                        // connu un peu après le réveil
            wait(200)
            compare(screen.currentIndex, 0)
            apps.setProperty(tile.appIndex, "running", true)
            tryCompare(screen, "currentIndex", 2, 500)
            apps.setProperty(tile.appIndex, "running", false)
            screen.currentIndex = 0
            SystemStatus.resumed()                        // trop tard : la sélection ne bouge plus
            wait(Theme.companionWait + 300)
            apps.setProperty(tile.appIndex, "running", true)
            wait(200)
            compare(screen.currentIndex, 0)
            apps.setProperty(tile.appIndex, "running", false)
        }

        // Écran de veille : l'accueil est caché dessous ; à la sortie, il revient en éventail
        // (MotionReveil, returnStyle « idle »).
        function test_5j_idleExitFansTheCovers() {
            sleepScreen.sleep()
            verify(sleepScreen.asleep)
            verify(screen.launching)
            compare(screen.returnStyle, "idle")
            keyClick(Qt.Key_Down)                         // une touche : la sortie
            verify(!sleepScreen.asleep)
            verify(!screen.launching)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
        }

        function test_6_companionLaunchWithUpdate() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var before = stackView.pushes, cancels = CompanionClient.cancels
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            compare(CompanionClient.launched, "game-0")
            tryCompare(launchScreen, "active", true, 1000)
            compare(launchScreen.steps.length, 3)
            verify(launchScreen.cancellable)

            CompanionClient.launchStateChanged("s", "game-0", "CHECKING")
            compare(launchScreen.step, 0)
            CompanionClient.updateRequired("s", "game-0", 2576980378)     // 2,4 Go
            verify(updateDialog.visible)
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Return)               // « Mettre à jour »
            compare(CompanionClient.updateAnswers[CompanionClient.updateAnswers.length - 1], true)
            compare(launchScreen.steps.length, 4)
            compare(launchScreen.steps[1], "Mise à jour de 2,4 Go sur le PC…")
            compare(launchScreen.step, 1)
            CompanionClient.updateProgress("s", 50, 1, 2, -1)
            compare(launchScreen.progress, 0.5)         // l'anneau se remplit
            CompanionClient.updateProgress("s", 50, 1, 2, 241)          // Steam a raté un essai
            compare(launchScreen.steps[1], "Steam réessaie dans 5 min…")
            CompanionClient.updateProgress("s", 60, 6, 10, -1)          // il télécharge de nouveau
            compare(launchScreen.steps[1], "Mise à jour de 2,4 Go sur le PC…")
            CompanionClient.launchStateChanged("s", "game-0", "ARMING")
            compare(launchScreen.step, 2)

            wait(1200)                              // l'écran est ouvert depuis longtemps…
            compare(stackView.pushes, before)       // …mais pas de flux avant le READY de l'hôte
            CompanionClient.launchReady("s", "Minecraft")
            compare(stackView.pushes, before + 1)
            compare(launchScreen.step, 3)
            verify(InputStatus.streamMenuInfo.holdUntilGame)   // le flux garde l'écran de lancement jusqu'au jeu
            verify(InputStatus.streamMenuInfo.watchSession)    // et se ferme dès que le PC finit la session
            home.appModel.lastSession.sessionFinished(0)
            compare(CompanionClient.cancels, cancels)
        }

        // Mise à jour en attente annoncée par le PC : « Mettre à jour » au lieu de « Jouer », sa
        // taille sous le titre, et le lancement l'accepte sans redemander. Son échec est dit en clair.
        function test_6b_pendingUpdateReplacesPlay() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var details = CompanionClient.details
            CompanionClient.details = Object.assign({}, details,
                { "game-0": { isInstalled: true, updateRequired: true, updateSizeBytes: 377837184 } })
            CompanionClient.libraryChanged()
            try {
                tryCompare(screen, "playLabel", "Mettre à jour", 1000)
                var answers = CompanionClient.updateAnswers.length
                keyClick(Qt.Key_Return)
                tryCompare(launchScreen, "active", true, 1000)
                CompanionClient.updateRequired("s", "game-0", 377837184)
                verify(!updateDialog.visible)                                   // pas de seconde question
                compare(CompanionClient.updateAnswers.length, answers + 1)
                compare(CompanionClient.updateAnswers[answers], true)
                compare(launchScreen.steps[1], "Mise à jour de 360,3 Mo sur le PC…")
                CompanionClient.launchFailed("s", "UPDATE_FAILED", "maj bloquée (aucune progression)")
                compare(launchScreen.errorTitle, "La mise à jour a échoué")
                compare(launchScreen.error, "Steam n'a pas pu mettre le jeu à jour sur Djinger. Réessayez dans un instant.")
                keyClick(Qt.Key_Escape)
                verify(!screen.launching)
            } finally {
                CompanionClient.details = details
                CompanionClient.libraryChanged()
            }
            tryCompare(screen, "playLabel", "", 1000)
        }

        function test_7_companionLaunchCancelledWithB() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var before = stackView.pushes, cancels = CompanionClient.cancels
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            keyClick(Qt.Key_Escape)                 // bouton B
            compare(CompanionClient.cancels, cancels + 1)
            verify(!screen.launching)
            tryCompare(launchScreen, "active", false, 2000)
            wait(1200)
            compare(stackView.pushes, before)       // aucun flux n'a démarré
            keyClick(Qt.Key_Right)                  // l'accueil a repris la main
            compare(screen.currentIndex, 1)
        }

        function test_8_companionLaunchError() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            CompanionClient.launchFailed("s", "GAME_NOT_INSTALLED", "note de débogage du PC")
            compare(launchScreen.errorTitle, "Le lancement a échoué")
            compare(launchScreen.error, "Ce jeu n'est plus installé sur Djinger.")   // pas la note du PC
            var cancels = CompanionClient.cancels
            keyClick(Qt.Key_Escape)                 // B ferme l'écran d'erreur, sans rien annuler côté PC
            compare(CompanionClient.cancels, cancels)
            verify(!screen.launching)
        }

        // Notre session finie sur le PC avant le flux (question de mise à jour sans réponse 5 min) :
        // l'échec est dit tout de suite, pas d'attente sans fin ; ERROR attend la raison (LAUNCH_ERROR).
        function test_8a_companionSessionEndedBeforeTheStream() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            CompanionClient.launchStateChanged("s", "game-0", "CHECKING")
            CompanionClient.launchStateChanged("s", "game-0", "ERROR")
            compare(launchScreen.error, "")
            CompanionClient.launchStateChanged("s", "game-0", "ABORTED")
            compare(launchScreen.errorTitle, "Le lancement a échoué")
            compare(launchScreen.error, "Le lancement a été interrompu sur Djinger.")
            keyClick(Qt.Key_Escape)
            verify(!screen.launching)
        }

        // Un autre jeu tient la session du PC : son nom est dit.
        function test_8b_companionLaunchOtherGameRunning() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            CompanionClient.launchFailed("", "SESSION_ACTIVE", "Garry's Mod")
            compare(launchScreen.error, "Garry's Mod est encore ouvert sur Djinger. Fermez-le, puis réessayez.")
            keyClick(Qt.Key_Escape)
            verify(!screen.launching)
        }

        // Session fantôme : le PC dit SESSION_ACTIVE alors qu'aucun jeu n'y tourne. Elle est annulée
        // et le jeu relancé, une seule fois ; un second refus est dit.
        function test_8c_companionPhantomSessionIsCancelledOnce() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var calls = CompanionClient.phantomCancels.length
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            CompanionClient.launchFailed("aaaaaaaabbbbccccddddeeeeeeeeeeee", "SESSION_ACTIVE", "Minecraft")
            compare(CompanionClient.phantomCancels.length, calls + 1)
            compare(CompanionClient.phantomCancels[calls], "aaaaaaaabbbbccccddddeeeeeeeeeeee:game-0")
            compare(launchScreen.error, "")                  // la relance est en cours
            CompanionClient.launchFailed("aaaaaaaabbbbccccddddeeeeeeeeeeee", "SESSION_ACTIVE", "Minecraft")
            compare(CompanionClient.phantomCancels.length, calls + 1)
            compare(launchScreen.error, "Minecraft est encore ouvert sur Djinger. Fermez-le, puis réessayez.")
            keyClick(Qt.Key_Escape)
            verify(!screen.launching)
        }

        function test_9a_companionBackgroundReplacesTheBoxArt() {
            CompanionClient.backgrounds = { "game-1": "file:///cache/bg-elden.jpg" }
            CompanionClient.libraryChanged()
            verify(screen.backdrop.toString().endsWith("art/minecraft.jpg"))   // pas d'image 16:9 : la jaquette
            keyClick(Qt.Key_Right)
            compare(screen.backdrop.toString(), "file:///cache/bg-elden.jpg")
            CompanionClient.backgrounds = {}
            CompanionClient.libraryChanged()
        }

        // Un logo dans la bibliothèque du Companion : il remplace le titre en texte.
        // Accueil CocoOS : le titre reste en texte sous le carrousel, même quand le Companion a
        // un logo (le logo est passé à HomeScreen pour la fiche).
        function test_9a_titleStaysTextWithACompanionLogo() {
            CompanionClient.logos = { "game-1": Qt.resolvedUrl("art/logo-elden.png").toString() }
            CompanionClient.libraryChanged()
            keyClick(Qt.Key_Right)                          // Elden Ring
            verify(screen.logo.toString().endsWith("art/logo-elden.png"))
            compare(find(screen, "showLogo"), null)
            compare(screen.title, "Elden Ring")
            CompanionClient.logos = {}
            CompanionClient.libraryChanged()
        }

        function test_9b_soundsSetting() {
            keyClick(Qt.Key_Hangup)
            keyClick(Qt.Key_PageDown)                       // onglet Console (R1)
            for (var i = 0; i < 3; i++) keyClick(Qt.Key_Down)
            var row = screen.optionRows[3]
            var sons = function() { return screen.optionRows[3].index }
            compare(row.label, "Sons")
            verify(row.toggle)                              // un interrupteur
            compare(row.options[row.index], "Activés")
            keyClick(Qt.Key_Right)                          // → vers l'état déjà là : une butée
            verify(screen.options.bump < 1)
            compare(screen.options.bumpDir, 1)
            wait(Theme.pressDuration + 50)
            compare(sons(), 1)
            keyClick(Qt.Key_Left)                           // ← coupe, après l'étirement du pouce
            compare(sons(), 1)
            tryVerify(function() { return sons() === 0 }, Theme.pressDuration + 200)
            verify(!Sounds.enabled)
            keyClick(Qt.Key_Right)                          // → active
            tryVerify(function() { return sons() === 1 }, Theme.pressDuration + 200)
            verify(Sounds.enabled)
            keyClick(Qt.Key_Return)                         // A bascule, au relâché
            compare(sons(), 0)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Escape)                         // refermé avant la fin de l'étirement :
            compare(sons(), 1)                              // la valeur est appliquée quand même
            verify(Sounds.enabled)
            Sounds.enabled = false
        }

        // Langue : écrite dans les préférences Moonlight, qui rechargent la traduction
        // (pas de traduction chargée dans le harnais : les textes restent en français).
        function test_9b_languageSetting() {
            keyClick(Qt.Key_Hangup)
            keyClick(Qt.Key_PageDown)                       // onglet Console (R1)
            for (var i = 0; i < 5; i++) keyClick(Qt.Key_Down)
            var retranslations = StreamingPreferences.retranslations
            compare(screen.optionRows[5].label, "Langue")
            compare(screen.optionRows[5].options[screen.optionRows[5].index], "Français")
            keyClick(Qt.Key_Right)
            compare(StreamingPreferences.language, StreamingPreferences.LANG_EN)
            compare(StreamingPreferences.retranslations, retranslations + 1)
            compare(screen.optionRows[5].options[screen.optionRows[5].index], "English")
            compare(home.humanSize(1.5 * 1024 * 1024 * 1024), "1.5 Go")   // virgule → point
            keyClick(Qt.Key_Left)
            compare(StreamingPreferences.language, StreamingPreferences.LANG_FR)
            compare(home.humanSize(1.5 * 1024 * 1024 * 1024), "1,5 Go")
            keyClick(Qt.Key_Escape)
        }

        // Vibrations : chaque son joué est transmis à InputStatus (qui choisit lesquels vibrent),
        // même sons coupés.
        function test_9b_rumbleFollowsSounds() {
            InputStatus.feedbacks = []
            keyClick(Qt.Key_Left)                           // (carrousel en boucle : plus de butée)
            verify(InputStatus.feedbacks.indexOf("nav_move") >= 0, JSON.stringify(InputStatus.feedbacks))   // nom du pack CocoOS
        }

        // « Réduire les animations » : plus de ressort, tout de suite. (Le flou des textes en
        // transition est retiré partout depuis le 2026-11-04, à la demande de Coco.)
        function test_9b_reduceMotion() {
            keyClick(Qt.Key_Hangup)
            keyClick(Qt.Key_PageDown)                       // onglet Console (R1)
            for (var i = 0; i < 4; i++) keyClick(Qt.Key_Down)
            compare(screen.optionRows[4].label, "Réduire les animations")
            verify(!Theme.reducedMotion)
            verify(Theme.springSnappy.duration > Theme.reducedSpring.duration)
            keyClick(Qt.Key_Return)                         // A bascule, au relâché
            verify(Theme.reducedMotion)
            compare(Theme.springSnappy, Theme.reducedSpring)
            compare(Theme.swapBlur, 0)
            keyClick(Qt.Key_Return)
            verify(!Theme.reducedMotion)
            compare(Theme.swapBlur, 0)
            compare(Theme.homeTitleBlur, 0)
            keyClick(Qt.Key_Escape)
        }

        // Onglet Console (OptionsFeuille) : « Écran et son » (luminosité, volume), puis
        // « Console » (veille, sons, animations, langue) et « Tous les réglages ». L1 / R1
        // (InputStatus) changent d'onglet.
        function test_9c_consoleSettings() {
            keyClick(Qt.Key_Hangup)
            InputStatus.bumperPressed(1)
            compare(screen.optionRows.map(function(r) { return r.label }),
                    ["Luminosité", "Volume", "Veille après", "Sons", "Réduire les animations", "Langue",
                     "Tous les réglages"])
            compare(screen.optionRows.map(function(r) { return r.group }),
                    ["screen", "screen", "console", "console", "console", "console", "console"])
            verify(screen.optionRows[0].slider && screen.optionRows[1].slider)   // des curseurs
            var light = SystemStatus.brightness, volume = SystemStatus.volume   // (60 et 75 au départ)
            keyClick(Qt.Key_Right)                          // luminosité + 1 %
            compare(SystemStatus.brightness, light + 1)
            compare(screen.optionRows[0].value, light + 1)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Left)    // volume - 1 %
            compare(SystemStatus.volume, volume - 1)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Right)   // veille : 5 → 10 min
            compare(screen.optionRows[2].options[screen.optionRows[2].index], "10 min")
            InputStatus.bumperPressed(-1)                   // retour à l'onglet Stream
            compare(screen.optionRows[0].label, "Profil")
            keyClick(Qt.Key_Escape)
        }

        // « Tous les réglages » : les Réglages plein écran, menu à gauche, page à droite. La page
        // suit la rubrique ; → (ou LB / RB) y entre, B revient au menu puis referme. Ce qui y est
        // réglé est écrit dans la conf, relue telle quelle au démarrage suivant.
        function test_9c_allSettings() {
            var settings = find(home, "contentFocused")
            keyClick(Qt.Key_Hangup)
            InputStatus.bumperPressed(1)
            for (var i = 0; i < 6; i++) keyClick(Qt.Key_Down)
            compare(screen.optionRows[screen.options.current].key, "settings")
            keyClick(Qt.Key_Return)
            verify(settings.opened && !screen.options.opened)
            verify(screen.panelOpen)
            compare(settings.pages.map(function(p) { return p.key }),
                    ["wifi", "pads", "pc", "screen", "mic", "battery", "sleep", "profiles", "general", "accessibility"])
            compare(settings.pages[settings.page].label, "Wi-Fi")
            compare(settings.rows[0].label, "Maison")       // le réseau connecté, en carte
            verify(settings.rows[0].info)
            keyClick(Qt.Key_Down)                           // Bluetooth et manettes : sa page suit
            compare(settings.rows.map(function(r) { return r.label }), ["Glyphes à l'écran", "Vibrations"])
            keyClick(Qt.Key_Right)                          // → : dans la page
            verify(settings.contentFocused)
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Right)  // Glyphes : Xbox, puis PlayStation
            compare(Theme.buttonLayout, "playstation")
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Left)    // Vibrations : Légères → Off
            compare(settings.rows[1].options[settings.rows[1].index], "Off")
            keyClick(Qt.Key_Escape)                         // B : au menu
            verify(!settings.contentFocused && settings.opened)
            for (i = 0; i < 5; i++) keyClick(Qt.Key_Down)   // Mise en veille, après Micro
            compare(settings.pages[settings.page].key, "sleep")
            keyClick(Qt.Key_PageDown)                       // RB : dans la page
            keyClick(Qt.Key_Right)                          // 5 → 10 min
            compare(settings.pages[settings.page].value, "10 min")
            keyClick(Qt.Key_PageUp)                         // LB : au menu
            keyClick(Qt.Key_Escape)                         // B : refermé, l'accueil reprend la main
            verify(!settings.opened && !screen.panelOpen)

            // La conf, relue comme au démarrage suivant (Settings l'écrit un peu après).
            wait(Theme.confWriteDelay)
            var conf = Qt.createQmlObject('import QtCore; Settings { category: "ConsoleUi"; property string buttonLayout; '
                                          + 'property real haptics; property int idleSeconds }', home)
            compare([conf.buttonLayout, conf.haptics, conf.idleSeconds], ["playstation", 0, 600])
            conf.destroy()
            home.applyOption("buttons", 0)                  // (remis : Auto, légères, 5 min)
            home.applyOption("rumble", 1)
            home.applyOption("sleep", 3)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
        }

        // ≡ (Start, même touche que Y) : la recherche ; Y garde les options. Un résultat choisi :
        // l'accueil le montre (catégorie Tout), la recherche est retenue.
        function test_9c_searchFromStart() {
            var search = find(home, "found")
            keyClick(Qt.Key_Hangup)                         // Y : les options
            verify(screen.options.opened && !search.opened)
            keyClick(Qt.Key_Escape)
            InputStatus.start = true
            keyClick(Qt.Key_Hangup)                         // ≡ : la recherche
            InputStatus.start = false
            verify(search.opened && !screen.options.opened)
            verify(screen.panelOpen)
            search.panel.setText("eld")
            compare(search.found.map(function(r) { return r.name }), ["Elden Ring"])
            InputStatus.start = true
            keyClick(Qt.Key_Hangup)                         // ≡ au clavier : les résultats
            InputStatus.start = false
            compare(search.zone, "results")
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // A : ce jeu
            verify(!search.opened)
            compare(screen.title, "Elden Ring")
            compare(search.recent[0], "eld")
            keyClick(Qt.Key_Left)                           // la manette est revenue au carrousel
            verify(screen.title !== "Elden Ring")
        }

        // Le Companion est découvert mais pas appairé : son écran de code remplace
        // l'accueil et prend la manette, puis la rend à l'étagère une fois appairé.
        function test_9c_companionPairingTakesThePad() {
            // Pas de mDNS (Tailscale…) : le Companion est cherché à l'adresse du PC Moonlight.
            tryCompare(CompanionClient, "probedAddress", "192.168.1.20")
            var preference = home.preferredHost
            home.preferredHost = home.activeHostName
            CompanionClient.hostAddress = CompanionClient.probedAddress
            CompanionClient.certFingerprint = "ab12"
            verify(screen.staged)
            keyClick(Qt.Key_Up)                             // 1re case : 0 → 1
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Down)   // 2e case : 0 → 9
            compare(screen.currentIndex, 0)                 // l'étagère n'a rien reçu
            keyClick(Qt.Key_Return)
            compare(CompanionClient.confirmedCode, "190000")
            var pairing = find(home, "errorText")
            CompanionClient.pairingFailed("PAIR_INVALID", 0) // code refusé : les cases se secouent
            compare(pairing.errorText, "Code incorrect — réessayez.")
            tryVerify(function() { return find(pairing, "shakeProgress").shakeProgress < 1 }, 300)
            CompanionClient.pairingFailed("PAIR_RATE_LIMITED", 290)    // 429 + Retry-After
            compare(pairing.errorText, "Trop de tentatives. Réessayez dans 5 min.")
            CompanionClient.paired = true
            verify(!screen.staged)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
            CompanionClient.certFingerprint = ""
            CompanionClient.hostAddress = ""
            home.preferredHost = preference
        }

        // Au prochain démarrage, l'accueil s'ouvre sur le dernier jeu lancé : il est retenu
        // (`lastGame`, `recentGames`) et l'étagère le met en tête. (Un deuxième ConsoleHome dans
        // le même processus prenait 25-30 s et ~3 Go à se créer : la suite ne tenait plus en mémoire.)
        function test_9d_reopensOnTheLastGamePlayed() {
            ignoreWarning(/.*/)
            for (var i = 0; i < 3; i++) keyClick(Qt.Key_Right)  // Hades II
            var before = stackView.pushes
            keyClick(Qt.Key_Return)
            tryCompare(stackView, "pushes", before + 1, 3000)
            home.appModel.lastSession.sessionFinished(0)
            compare(home.idleStatus.lastGame.title, "Hades II")  // retenu (consoleConfig.lastGame, recentGames)
            home.rebuildShelf()
            compare(home.allTiles[0].name, "Hades II")          // le plus récent passe en tête
            Sounds.enabled = false
        }

        // PC endormi : A le réveille d'abord (première étape du lancement), puis le
        // lancement reprend tout seul quand il répond.
        function test_9g_launchWakesTheSleepingPc() {
            var pc = home.computerModel
            pc.setProperty(0, "online", false)
            var wakes = pc.wakes, before = stackView.pushes, name = screen.title
            ignoreWarning(/.*/)
            keyClick(Qt.Key_Return)
            compare(pc.wakes, wakes + 1)
            tryCompare(launchScreen, "active", true, 1000)
            compare(launchScreen.steps[0], "Réveil de Djinger…")
            compare(launchScreen.step, 0)
            wait(1200)
            compare(stackView.pushes, before)       // rien tant que le PC dort
            pc.setProperty(0, "online", true)
            tryCompare(launchScreen, "step", 2, 2000)   // réveil fait, lancement fait : ouverture du flux
            compare(launchScreen.steps.length, 3)
            compare(launchScreen.steps[1], "Lancement de " + name + "…")
            tryCompare(stackView, "pushes", before + 1, 2000)
            home.appModel.lastSession.sessionFinished(0)
        }

        // PC réveillé, son Companion pas encore là : le lancement l'attend (sinon il part en direct, sur le
        // bureau de Windows), que A ait été pressé avant ou après le retour du PC ; passé le délai, en direct.
        function test_9g2_launchWaitsForTheBootingCompanion() { bootingLaunch(true, true) }
        function test_9g3_launchJustAfterThePcIsBack() { bootingLaunch(false, true) }
        function test_9g4_launchWithoutCompanionAfterTheWait() { bootingLaunch(false, false) }
        function bootingLaunch(early, arrives) {
            var pc = home.computerModel
            if (!arrives) ignoreWarning(/.*/)            // (le flux factice)
            CompanionClient.paired = true
            CompanionClient.eventsConnected = false
            CompanionClient.launched = ""
            pc.setProperty(0, "online", false)
            home.wakeHost(true)
            var before = stackView.pushes
            if (early) keyClick(Qt.Key_Return)
            pc.setProperty(0, "online", true)
            if (!early) keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            wait(1200)
            compare(launchScreen.step, 0)
            compare(stackView.pushes, before)
            verify(home.companionDue - Date.now() > 30000)
            if (arrives) {
                CompanionClient.eventsConnected = true
                tryVerify(function() { return CompanionClient.launched !== "" }, 1000)
                compare(stackView.pushes, before)       // au READY du PC, pas avant
                home.launchFailed("")
                launchScreen.close(true)
            } else {
                home.companionDue = Date.now()
                tryCompare(stackView, "pushes", before + 1, 2000)
                compare(CompanionClient.launched, "")
                home.appModel.lastSession.sessionFinished(0)
            }
            CompanionClient.paired = false
            CompanionClient.eventsConnected = false
        }

        // Au démarrage, un PC connu mais hors ligne est réveillé d'office, une fois.
        // Sans jeu à afficher, l'écran de recherche propose A pour le réveiller.
        function test_9h_offlinePcIsWokenAtStartAndOnDemand() {
            var pc = home.computerModel
            var wakes = pc.wakes
            pc.setProperty(0, "online", false)
            home.autoWakeDone = false
            tryCompare(pc, "wakes", wakes + 1, Theme.autoWakeDelay + 1000)
            verify(home.waking)
            home.waking = false                     // (sans réponse du PC)
            home.wakeFailed = true
            home.appModel.clear()                   // pas de jeu : l'écran de recherche
            tryCompare(screen, "staged", true, 1000)
            keyClick(Qt.Key_Return)                 // A : réessayer
            compare(pc.wakes, wakes + 2)
            pc.setProperty(0, "online", true)
            verify(!home.waking && !home.wakeFailed)
            home.rebuildAppModel()
        }

        // Le réveil d'office est celui du démarrage : un PC vu en ligne puis éteint le reste.
        function test_9h2_pcTurnedOffLaterStaysOff() {
            var pc = home.computerModel
            pc.setProperty(0, "online", false)
            home.autoWakeDone = false
            pc.setProperty(0, "online", true)
            var wakes = pc.wakes
            pc.setProperty(0, "online", false)
            wait(Theme.autoWakeDelay + 500)
            compare(pc.wakes, wakes)
            verify(!home.waking)
            pc.setProperty(0, "online", true)
        }

        // Bouton Home sans partie en cours : le menu d'alimentation (MenuAlimentation) ; ◀ ▶
        // choisissent, A suffit (au relâché), Home le referme.
        function test_9i_homeButtonOpensThePowerMenu() {
            var power = find(home, "holdDone")
            SystemStatus.lastPower = ""
            InputStatus.homePressed()
            verify(power.opened)
            compare(power.actions, ["suspend", "reboot", "poweroff"])
            compare(power.current, 0)
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Right)
            compare(power.current, 2)
            keyClick(Qt.Key_Right)                        // au bout
            compare(power.current, 2)
            keyRelease(Qt.Key_Return)                     // un relâché sans appui : rien
            compare(SystemStatus.lastPower, "")
            keyPress(Qt.Key_Return)
            compare(SystemStatus.lastPower, "")           // rien à l'appui
            keyRelease(Qt.Key_Return)
            verify(!power.opened)
            // L'extinction s'anime (MotionExtinction), puis logind ; sans effet, l'accueil revient.
            verify(screen.launching && screen.leaveStyle === "collapse")
            compare(SystemStatus.lastPower, "")
            tryCompare(SystemStatus, "lastPower", "poweroff", 8000)
            // SEC-C-09 : logind refuse → l'écran d'extinction se retire de lui-même.
            SystemStatus.powerFailed("poweroff", "refus de test")
            verify(!screen.launching)
            InputStatus.homePressed(); verify(power.opened)
            InputStatus.homePressed(); verify(!power.opened)    // Home le referme
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)               // la manette est revenue au carrousel
        }

        // Ctrl + Maj + Alt + Tab : le bouton Home au clavier (Qt dit Backtab avec Maj).
        function test_9i_keyboardHomeShortcut() {
            var power = find(home, "holdDone")
            var all = Qt.ControlModifier | Qt.AltModifier | Qt.ShiftModifier
            keyClick(Qt.Key_Tab, all); verify(power.opened)
            keyClick(Qt.Key_Backtab, all); verify(!power.opened)
            keyClick(Qt.Key_Backtab, all); verify(power.opened)
            keyClick(Qt.Key_Escape); verify(!power.opened)   // B l'annule
        }

        // Réglages posés : l'accueil dessous ne se dessine plus et ne s'anime plus ; il est là dès le début
        // du fondu de sortie, avec la manette.
        function test_9i_homeIsNotDrawnUnderSettings() {
            var settings = find(home, "contentFocused")
            verify(screen.visible)
            home.openSettings("general")
            verify(screen.visible)                              // le fondu d'entrée se voit par-dessus l'accueil
            tryCompare(screen, "visible", false, 2000)
            verify(!screen.lively)
            settings.close()
            tryVerify(function() { return settings.opacity < 1 }, 2000)
            verify(screen.visible)
            tryCompare(settings, "opacity", 0, 2000)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
            verify(screen.lively)
        }

        // Windows : CocoOS se quitte par le menu Home, même sans partie ni second profil.
        function test_9i_homeMenuQuitsTheDesktopApp() {
            SystemStatus.desktopApp = true
            InputStatus.homePressed()
            var menu = dialog("Menu")
            SystemStatus.desktopApp = false
            verify(menu && menu.activeFocus)
            compare(menu.labels, ["Alimentation", "Quitter CocoOS"])
            InputStatus.homePressed()
            verify(!menu.opened)
        }

        // Une partie en cours : le menu Home garde Reprendre / Quitter, et « Alimentation » mène
        // au menu d'alimentation.
        function test_9i_homeMenuDuringAGame() {
            var apps = home.appModel, power = find(home, "holdDone")
            apps.runningName = "Hades II"
            InputStatus.homePressed()
            var menu = dialog("Menu")
            verify(menu)
            compare(menu.labels, ["Reprendre Hades II", "Quitter Hades II", "Alimentation"])
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)
            tryVerify(function() { return power.opened && power.activeFocus }, 1000)
            keyClick(Qt.Key_Escape)                       // (elle a bien la manette)
            verify(!power.opened)
            apps.runningName = ""
        }

        // Le menu Home s'ouvre par-dessus une couche (Réglages, recherche, choix du PC, choix d'image,
        // fiche) ; B le referme et la manette revient à cette couche, pas au carrousel caché. Qui joue ?
        // se referme comme par B (le menu le propose). Pendant une saisie (clavier, code), Home attend.
        function test_9i_homeGivesTheFocusBackToTheLayerBelow() {
            var top = home.Window.window.contentItem
            var power = find(home, "holdDone")
            var inside = function(layer) {
                for (var i = home.Window.activeFocusItem; i; i = i.parent) if (i === layer) return true
                return false
            }
            var page = findItem(function(c) { return c.manageable !== undefined && c.uninstalling !== undefined })
            var layers = [
                { name: "Réglages", item: find(home, "contentFocused"), open: function() { home.openSettings("general") } },
                { name: "recherche", item: findItem(function(c) { return c.qwerty !== undefined && c.recent !== undefined && c.games !== undefined }),
                  open: function() { home.openSearch() } },
                { name: "choix du PC", item: find(top, "hosts"), open: function() { home.openHostPicker() } },
                { name: "choix d'image", item: findItem(function(c) { return c.uploadQr !== undefined }),
                  open: function() { home.openArtPicker({ id: "game-1", name: "Elden Ring", coverChoices: [], backgroundChoices: [] }, "cover") } },
                { name: "fiche", item: page, open: function() { page.open() } }
            ]
            var apps = home.appModel
            for (var game = 0; game < 2; game++) {          // sans partie : le menu d'alimentation ; avec : le menu Home
                apps.runningName = game ? "Hades II" : ""
                for (var k = 0; k < layers.length; k++) {
                    var l = layers[k]
                    verify(l.item, l.name)
                    l.open()
                    tryVerify(function() { return inside(l.item) }, 2000, l.name + " : ouvert")
                    InputStatus.homePressed()
                    var menu = game ? dialog("Menu") : power
                    verify(menu && menu.opened && menu.activeFocus, l.name + " : menu")
                    keyClick(Qt.Key_Escape)                  // B
                    verify(!menu.opened)
                    verify(inside(l.item), l.name + " : la manette revient à la couche, pas à " + home.Window.activeFocusItem)
                    if (l.item === page) page.close(); else l.item.close()
                    tryVerify(function() { return inside(screen) }, 2000, l.name + " : fermé")
                }
            }
            apps.runningName = ""
            // Qui joue ? (deux profils : le menu Home, avec « Changer de profil ») se referme.
            profileReset()
            home.addProfile("Ami")
            home.openWhoPlays()
            var who = findItem(function(c) { return c.activeId !== undefined && c.opened })
            verify(who && inside(who))
            InputStatus.homePressed()
            verify(!who.opened)
            var homeMenu = dialog("Menu")
            verify(homeMenu && homeMenu.activeFocus)
            keyClick(Qt.Key_Escape)
            tryVerify(function() { return inside(screen) })
            profileReset()
            // Une saisie en cours : Home ne fait rien, la manette y reste.
            var keyboard = find(home, "masked")
            home.openKeyboard("ssid", "Nom du réseau")
            verify(keyboard.opened)
            InputStatus.homePressed()
            verify(!power.opened && inside(keyboard))
            keyboard.cancel()
            var settings = find(home, "contentFocused")
            tryVerify(function() { return settings.opened })   // (annuler le nom du réseau rouvre le Wi-Fi)
            settings.close()
            tryVerify(function() { return inside(screen) })
        }

        // Touche power : appui court, la veille ; long (1,2 s), la pastille se remplit, puis le menu.
        function test_9i_powerKey() {
            var power = find(home, "holdDone")
            SystemStatus.lastPower = ""
            InputStatus.powerKey(true)
            verify(power.holding)
            InputStatus.powerKey(false)
            tryCompare(SystemStatus, "lastPower", "suspend", Theme.sleepAfter + 500)   // après l'animation
            SystemStatus.resumed()
            SystemStatus.lastPower = ""
            InputStatus.powerKey(true)
            tryVerify(function() { return power.opened }, Theme.powerHold + 500)
            InputStatus.powerKey(false)                   // relâchée après : le menu reste
            verify(power.opened)
            compare(SystemStatus.lastPower, "")
            keyClick(Qt.Key_Escape)
        }

        // Quitté par le menu en jeu : « Quitter » ferme le jeu sur le PC, « Retour à
        // l'accueil » ne fait rien de plus, une action d'alimentation part aussitôt
        // (déjà confirmée dans le menu).
        function test_9j_leavingAGameFromTheInGameMenu() {
            var apps = home.appModel
            apps.runningName = "Hades II"
            var quits = apps.quits
            InputStatus.streamExit = "quit"
            home.streamStarted = true
            home.returnedHome()
            compare(apps.quits, quits + 1)
            ComputerManager.quitAppCompleted(null)          // le PC répond : la fermeture se termine ici
            tryVerify(function() { return !screen.launching }, 3000)

            InputStatus.streamExit = "home"
            home.streamStarted = true
            home.returnedHome()
            compare(apps.quits, quits + 1)
            verify(!dialog("Menu"))

            SystemStatus.lastPower = ""
            InputStatus.streamExit = "suspend"
            home.streamStarted = true
            home.returnedHome()
            compare(SystemStatus.lastPower, "suspend")
            apps.runningName = ""
            home.homeGuardUntil = 0
        }

        // Quitter le jeu depuis le menu en jeu : le rideau CocoOS couvre l'accueil, dit
        // « Fermeture de … », garde la manette, et se lève à la réponse du PC.
        function test_9n_curtainWhileQuittingTheGame() {
            var apps = home.appModel
            apps.runningName = "Hades II"
            var quits = apps.quits
            curtain.cover()                         // posé au début du flux
            InputStatus.streamExit = "quit"
            home.streamStarted = true
            home.returnedHome()
            compare(apps.quits, quits + 1)
            verify(curtain.revealed && curtain.waiting)
            compare(curtain.status, "Fermeture de Hades II…")
            verify(screen.launching)                // l'accueil reste caché
            InputStatus.homePressed()               // la manette reste au rideau
            verify(!dialog("Menu"))
            ComputerManager.quitAppCompleted(null)
            tryCompare(curtain, "covering", false, 3000)   // après son temps minimal
            verify(!screen.launching)                      // l'accueil revient
            tryCompare(curtain, "visible", false, 3000)
            apps.runningName = ""
            home.homeGuardUntil = 0
        }

        // Avec le Companion, « Quitter » lui demande de fermer le jeu (Apollo seul le laisserait
        // tourner sur le PC) ; Moonlight ne suit qu'après sa réponse, qu'il l'ait fermé ou non.
        function test_9n2_quitGoesThroughTheCompanion() {
            var apps = home.appModel
            apps.runningName = "Hades II"
            var quits = apps.quits, companionQuits = CompanionClient.companionQuits
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            curtain.cover()
            InputStatus.streamExit = "quit"
            home.streamStarted = true
            home.returnedHome()
            compare(CompanionClient.companionQuits, companionQuits + 1)
            compare(apps.quits, quits)                     // pas encore Moonlight
            verify(curtain.waiting)
            CompanionClient.gameQuitDone(true)
            compare(apps.quits, quits + 1)
            ComputerManager.quitAppCompleted(null)
            tryCompare(curtain, "covering", false, 3000)
            home.quitRunningGame()                         // refus du Companion : Moonlight quand même
            compare(CompanionClient.companionQuits, companionQuits + 2)
            CompanionClient.gameQuitDone(false)
            compare(apps.quits, quits + 2)
            CompanionClient.paired = false
            CompanionClient.eventsConnected = false
            apps.runningName = ""
            home.homeGuardUntil = 0
        }

        // La veille : la touche qui réveille n'atteint pas l'accueil, la suivante si.
        function test_9k_sleepSwallowsTheWakingKey() {
            screen.currentIndex = 2
            sleepScreen.sleep()
            verify(sleepScreen.asleep)
            keyClick(Qt.Key_Right)
            verify(!sleepScreen.asleep)
            compare(screen.currentIndex, 2)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 3)
            sleepScreen.sleep()
            InputStatus.homePressed()                     // Home réveille, sans ouvrir le menu
            verify(!sleepScreen.asleep)
            verify(!dialog("Menu"))
        }

        // Veille pendant une partie : A (« Appuyez sur A pour reprendre ») relance le flux du jeu
        // en cours ; une autre touche ne fait que réveiller. Sans partie, A ne fait que réveiller.
        function test_9k_aResumesTheRunningGame() {
            var apps = home.appModel, tile = home.currentTile()
            sleepScreen.sleep()
            keyClick(Qt.Key_Return)                       // pas de partie : simple réveil
            verify(!sleepScreen.asleep)
            verify(!launchScreen.active)
            apps.setProperty(tile.appIndex, "running", true)
            apps.runningName = tile.name
            sleepScreen.sleep()
            keyClick(Qt.Key_Down)                         // une autre touche : simple réveil
            verify(!sleepScreen.asleep)
            verify(!launchScreen.active)
            sleepScreen.sleep()
            keyClick(Qt.Key_Return)
            verify(!sleepScreen.asleep)
            tryCompare(launchScreen, "active", true, 1000)
            launchScreen.cancelRequested()                // B : annule le lancement
            tryCompare(launchScreen, "active", false, 3000)
            apps.setProperty(tile.appIndex, "running", false)
            apps.runningName = ""
        }

        // Fermeture après inactivité : l'écran de veille couvre un jeu ouvert ; passé le délai
        // (30 min par défaut), il est fermé comme par « Quitter », et un toast le dit au réveil.
        // Une touche avant le délai annule.
        function test_9k2_idleClosesTheGame() {
            var apps = home.appModel, tile = home.currentTile()
            for (var i = 0; i < apps.count; i++) apps.setProperty(i, "running", false)
            compare(home.closeGameDelay, 30 * 60000)
            home.closeGameDelay = 400
            apps.setProperty(tile.appIndex, "running", true)
            apps.runningName = tile.name
            var quits = apps.quits
            sleepScreen.sleep()
            verify(home.idleStatus.session.closeAt instanceof Date)
            keyClick(Qt.Key_Down)                         // réveillée avant le délai : annulé
            wait(700)
            compare(apps.quits, quits)
            compare(home.idleStatus.session.closeAt, null)
            sleepScreen.sleep()
            tryCompare(apps, "quits", quits + 1, 2000)    // délai passé : fermé
            ComputerManager.quitAppCompleted(null)        // le PC répond (sinon le lancement suivant attend)
            apps.setProperty(tile.appIndex, "running", false)
            apps.runningName = ""
            keyClick(Qt.Key_Down)
            var toast = (function seek(item) {
                for (var j = 0; j < item.children.length; j++) {
                    var c = item.children[j]
                    if (c.show !== undefined && c.shown !== undefined && c.text !== undefined) return c
                    var deeper = seek(c)
                    if (deeper) return deeper
                }
                return null
            })(screen)
            tryVerify(function() { return toast.shown && toast.text === tile.name + " a été fermé pendant la veille" },
                      1000, toast.text)
            home.applyOption("closeGame", 3)              // Jamais : plus de fermeture
            apps.setProperty(tile.appIndex, "running", true)
            apps.runningName = tile.name                  // (sinon aucun jeu en cours : pas de `session.closeAt`)
            home.closedGame = ""                          // (le jeu fermé par la veille compte 8 s pour fermé)
            sleepScreen.sleep()
            compare(home.idleStatus.session.active, true)
            compare(home.idleStatus.session.closeAt, null)
            keyClick(Qt.Key_Down)
            apps.setProperty(tile.appIndex, "running", false)
            apps.runningName = ""
            home.applyOption("closeGame", 1)              // (remis : 30 min)
            home.closeGameDelay = 30 * 60000
        }

        // Réglages à part pour un jeu : ils ne touchent pas aux réglages communs, et ne
        // remplacent ceux-ci que le temps de sa session.
        function test_9m_gameWithItsOwnStreamSettings() {
            var p = StreamingPreferences
            p.fps = 60
            var name = screen.title
            home.applyOption("advanced", 1)                // (la ligne du jeu est un réglage avancé)
            keyClick(Qt.Key_Hangup)
            compare(fluxRow("profile").label, name)
            goTo("profile")
            keyClick(Qt.Key_Right)                          // « Réglages à part »
            goTo("fps")
            keyClick(Qt.Key_Right)                          // 60 → 90 images par seconde
            var fps = screen.optionRows.indexOf(fluxRow("fps"))
            compare(screen.optionRows[fps].options[screen.optionRows[fps].index], "90")
            compare(p.fps, 60)                              // les réglages communs n'ont pas bougé
            keyClick(Qt.Key_Escape)

            ignoreWarning(/.*/)
            var before = stackView.pushes
            keyClick(Qt.Key_Return)
            tryCompare(launchScreen, "active", true, 1000)
            tryCompare(stackView, "pushes", before + 1, 3000)
            compare(p.fps, 90)                              // le temps de la session…
            home.appModel.lastSession.sessionFinished(0)
            compare(p.fps, 60)                              // …puis les communs reviennent
            home.returnedHome()                             // (ce que fait la pile d'écrans au retour)

            keyClick(Qt.Key_Hangup)                         // retour aux réglages communs
            goTo("profile")
            keyClick(Qt.Key_Left)
            compare(fluxRow("fps").options[fluxRow("fps").index], "60")
            keyClick(Qt.Key_Escape)
        }

        // L'animation de démarrage attend que l'accueil sache quoi montrer : des jeux,
        // ou un écran qui n'attend plus le réseau (ici : PC hors ligne confirmé).
        function test_9n_bootWaitsForSomethingToShow() {
            verify(home.bootReady)                  // des jeux
            compare(SystemStatus.started, true)     // relevés lancés à la fin de l'animation
            var pc = home.computerModel
            home.appModel.clear()
            tryCompare(home, "bootReady", false)    // PC en ligne, bibliothèque vide : on attend
            compare(home.bootStep, "Chargement de la bibliothèque")
            pc.setProperty(0, "online", false)
            verify(home.bootReady)                  // hors ligne, confirmé : l'écran du PC éteint
            compare(home.bootStep, "Recherche de l’hôte")
            pc.setProperty(0, "online", true)
            home.rebuildAppModel()
            tryCompare(screen, "count", 10)
        }

        // Fin de l'animation de démarrage : l'accueil n'entre qu'à E + 250, et le logo
        // vole jusqu'à celui de la barre haute, au pixel près (BOOT_ANIMATION.md §11.6).
        Component { id: freshHome; ConsoleHome { anchors.fill: parent } }
        // Démarrage (Demarrage) : l'accueil est là, caché, pendant l'animation du O ; à sa sortie,
        // BootUnfold prend le relais (le O se déplie en jaquette), puis l'accueil revient en
        // éventail (returnStyle « boot »).
        function test_9o_bootUnfoldsIntoTheCover() {
            var h = createTemporaryObject(freshHome, window)
            h.setupDone = true                              // (configuration faite, même lancé seul)
            var sp = h.splash
            sp.speed = 0.0001                               // (le temps ne court pas tout seul…)
            var screen2 = find(h, "ready")
            tryVerify(function() { return sp.running && sp.readyAt >= 0 }, 10000)
            // …il avance à la main, depuis l'instant où le système est prêt.
            sp.running = false
            sp.speed = 1
            sp.t = sp.readyAt
            sp.advance(sp.exitAt - 1 - sp.t)
            verify(h.bootHidden && screen2.launching)       // caché sous l'animation
            verify(!sp.done)
            sp.running = true                               // (BootUnfold ne joue que s'il tourne)
            sp.advance(2)                                   // la sortie : le relais
            verify(sp.done)
            verify(h.bootHidden)                            // le O part vers la jaquette…
            tryVerify(function() { return !h.bootHidden }, Theme.bootUnfoldMove + 1000)   // …et l'accueil revient
            compare(screen2.returnStyle, "boot")
            verify(!screen2.launching)
        }

        // Défiler pendant le dépliage (signalé par Marco) : la copie figée de la jaquette ne
        // reste pas devant l'étagère qui bouge ; elle s'efface aussitôt, l'accueil revient.
        function test_9o_moveDuringUnfoldReleasesTheCopy() {
            var h = createTemporaryObject(freshHome, window)
            h.setupDone = true
            var sp = h.splash
            sp.speed = 0.0001
            var screen2 = find(h, "ready")
            tryVerify(function() { return sp.running && sp.readyAt >= 0 }, 10000)
            sp.running = false
            sp.speed = 1
            sp.t = sp.readyAt
            sp.advance(sp.exitAt - 1 - sp.t)
            sp.running = true
            sp.advance(2)
            verify(h.unfold.active && h.bootHidden)         // le O part encore vers la jaquette
            screen2.currentIndex = 1                        // la manette fait défiler
            verify(!h.bootHidden)                           // l'accueil revient tout de suite…
            tryVerify(function() { return !h.unfold.active }, 2 * Theme.bootHandover + 400)  // …sans la copie
        }

        // Sortie de veille : l'accueil rentre, le logo de la barre haute respire puis
        // revient tel quel ; la manette reste à l'accueil.
        function test_9p_wakeReplaysTheEntry() {
            var sp = home.splash, bar = screen.statusLogo
            home.playWake()
            sp.running = false
            verify(!screen.entryAllowed)
            sp.advance(200)                                 // u = 120 ms
            verify(screen.entryAllowed)
            verify(bar.opacity > 0 && bar.opacity < 1)
            verify(bar.lum < 1)
            sp.advance(400)                                 // u = 520 ms : le O respire
            verify(bar.oScale > 1)
            sp.advance(600)
            verify(sp.done)
            compare([bar.opacity, bar.lum, bar.oScale], [1, 1, 1])
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
        }

        // Première configuration, sur une conf vierge (SPEC 5.9) : Bonjour, Langue, Wi-Fi (mot
        // de passe au clavier à l'écran), PC, code, Bibliothèque, « Tout est prêt », l'accueil.
        function test_9l_firstRunSetup() {
            var setup = find(home, "firstStep")
            home.setupDone = false
            tryVerify(function() { return setup.shown && setup.activeFocus })
            compare(setup.step, "hello")
            verify(screen.launching)                        // l'accueil attend dessous
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(setup.step, "language")
            tryVerify(function() { return setup.activeFocus })
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // Français
            compare(StreamingPreferences.language, StreamingPreferences.LANG_FR)
            compare(setup.step, "wifi")
            tryVerify(function() { return setup.activeFocus })
            keyClick(Qt.Key_Down)
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // « Voisins » : protégé → le clavier
            var keyboard = find(home, "masked")
            verify(keyboard.opened && keyboard.masked)
            compare(keyboard.minLength, 8)
            keyClick(Qt.Key_S); keyClick(Qt.Key_E); keyClick(Qt.Key_C); keyClick(Qt.Key_R)
            keyClick(Qt.Key_E); keyClick(Qt.Key_T); keyClick(Qt.Key_1); keyClick(Qt.Key_2)
            keyClick(Qt.Key_Return)
            compare(WifiSetup.lastConnect.ssid, "Voisins")
            compare(WifiSetup.lastConnect.password, "secret12")
            WifiSetup.connectFinished(false, "Connexion impossible.", false)
            compare(setup.notice, "Connexion impossible.")   // l'échec, sous la liste
            WifiSetup.connectFinished(true, "", false)
            compare(setup.step, "pc")
            tryVerify(function() { return home.setupHosts.length === 1 })
            compare(home.setupHosts[0].name, "Djinger")
            compare(home.setupHosts[0].pill.text, "Sans jaquettes")   // pas de HostCompanion
            tryVerify(function() { return setup.activeFocus })
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // A : Associer
            compare(setup.step, "pair")
            verify(setup.pair.done)                         // déjà appairé : la coche
            tryVerify(function() { return setup.activeFocus })
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // Continuer
            compare(setup.step, "speed")                    // le test de connexion part seul
            var tests = CompanionClient.speedTests
            tryCompare(home.setupSpeed, "state", "testing")
            compare(setup.speedRows[0].key, "testing")
            CompanionClient.speedTestDone(85)
            tryCompare(home.setupSpeed, "state", "done")
            compare(setup.speedRows[0].key, "quality")      // un profil conseillé, déjà appliqué
            verify(home.setupSpeed.profile !== "")
            tryVerify(function() { return setup.activeFocus })
            keyClick(Qt.Key_Down)                           // Continuer
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(setup.step, "profile")                  // qui êtes-vous ? : prénom, photo, code
            compare(setup.profileRows.map(function(r) { return r.key }), ["name", "photo", "pin", "continue"])
            tryVerify(function() { return setup.activeFocus })
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)    // Continuer
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(setup.step, "profile")                  // pas sans code : on le choisit d'abord
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            verify(pad.opened)
            for (var k = 0; k < 4; k++) keyClick(Qt.Key_Return)   // 0000
            verify(pad.opened)                              // la confirmation
            for (k = 0; k < 4; k++) keyClick(Qt.Key_Return)
            verify(!pad.opened)
            compare(setup.step, "steam")                    // votre compte Steam (2 comptes sur le PC de démo)
            tryVerify(function() { return home.setupSteam.state === "done" })
            compare(setup.steamRows.map(function(r) { return r.key }),
                    ["steam:765611980001", "steam:765611980002", "missing", "continue"])   // (clé d'API déjà connue)
            compare(setup.steamRows[3].label, "Passer")     // aucun compte choisi
            tryVerify(function() { return setup.activeFocus })
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // Marco
            compare(home.activeProfileInfo.steam, "765611980001")
            compare(setup.steamRows[3].label, "Continuer")
            var switches = CompanionClient.accountSwitches.length
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)    // « Mon compte n'est pas dans la liste »
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(setup.steamRows.map(function(r) { return r.key }),
                    ["steam:765611980001", "steam:765611980002", "missing", "add", "continue"])
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)    // Continuer
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(CompanionClient.accountSwitches.length, switches)   // pas encore : à l'écran Bibliothèque
            compare(setup.step, "accounts")
            CompanionClient.libraries([ { pluginId: "cb91dfc9-b977-43bf-8e70-55f46e410fab", name: "Steam", clientInstalled: true,
                                          canConnect: true, connected: true },
                                        { pluginId: "00000002-dbd1-46c6-b5d0-b1ba559d10e4", name: "Epic", clientInstalled: true,
                                          canConnect: true, connected: false } ], true)
            compare(setup.accountRows.map(function(r) { return r.key }),
                    ["lib:00000002-dbd1-46c6-b5d0-b1ba559d10e4", "continue"])   // Steam a son écran
            tryVerify(function() { return setup.activeFocus })
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // Epic : se connecter sur le PC
            compare(CompanionClient.libraryConnects[CompanionClient.libraryConnects.length - 1], "00000002-dbd1-46c6-b5d0-b1ba559d10e4")
            keyClick(Qt.Key_Down)                           // Continuer
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(setup.step, "library")
            compare(CompanionClient.accountSwitches[switches], "765611980001")   // le compte bascule pendant les réglages
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            verify(setup.library.total > 0)
            compare(setup.library.covers.length, 10)                // les 10 jeux, sans l'application « Desktop »
            compare(setup.library.dimmed.filter(function(d) { return d }).length, 0)   // (aucun à télécharger ici)
            tryVerify(function() { return setup.activeFocus })
            compare(setup.library.rows.map(function(r) { return r.key }),
                    ["appearance", "accent", "buttons", "sounds", "uninstalled", "sleep"])
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)    // Boutons à l'écran : Auto → PlayStation
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Right)
            tryCompare(Theme, "buttonLayout", "playstation")
            keyClick(Qt.Key_Left); keyClick(Qt.Key_Left)     // retour à Auto (stub : aucune manette, Xbox)
            tryCompare(Theme, "buttonLayout", "xbox")
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)    // Jeux non installés : masqués
            keyClick(Qt.Key_Left)
            tryVerify(function() { return setup.library.rows[4].index === 0 })
            InputStatus.start = true                        // Start (≡) : Commencer
            keyPress(Qt.Key_Hangup); keyRelease(Qt.Key_Hangup)
            InputStatus.start = false
            tryVerify(function() { return home.setupDone }, 6000)   // « Tout est prêt », puis l'accueil
            verify(!setup.shown)
            tryVerify(function() { return !screen.launching })
            compare(screen.returnStyle, "boot")
            tryVerify(function() { return !setup.visible }, 2000)
            keyClick(Qt.Key_Right)                          // la manette est revenue à l'accueil
            compare(screen.currentIndex, 1)
            home.applySetupPref("uninstalled", 1)
        }

        function test_9ly_micPreviewWithoutHost() {
            var mic = CompanionClient.mic
            mic.supported = false
            var realGain = mic.gain, realSending = mic.sending
            var realSource = mic.source, realObserved = mic.observed
            home.openSettings("mic")
            var settings = find(home, "contentFocused")
            compare(settings.pages[settings.page].key, "mic")
            compare(settings.pages[settings.page].value, "Aperçu")
            compare(settings.rows[0].key, "mic:preview")
            verify(home.settingsMic !== mic)
            home.applySetting("mic:gain", 85)
            home.applySetting("mic:source", 2)
            home.applySetting("mic:listen", 1)
            compare(mic.gain, realGain)
            compare(mic.source, realSource)
            compare(mic.sending, realSending)
            compare(mic.observed, realObserved)
            verify(!mic.monitoring)
            // Source : un choix (SPEC §8), sur l'état simulé.
            home.settingAction("mic:source")
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Return)
            compare(home.settingsMic.source, 1)
            compare(mic.source, realSource)
            verify(settings.activeFocus)
            mic.supported = true // découverte tardive : l'aperçu reste fictif pendant cette ouverture
            verify(home.micSimulation)
            verify(!home.micPageShown)
            home.settingAction("mic:preview")
            var preview = find(home, "scenes")
            verify(preview.opened && preview.activeFocus)
            compare(InputStatus.previewState.scene, 0)
            InputStatus.bumperPressed(1)
            compare(InputStatus.previewState.scene, 1)
            keyClick(Qt.Key_Right)
            compare(preview.gain, 0.75)
            compare(mic.gain, realGain)
            var sleeper = find(home.Window.window.contentItem, "asleep")
            home.focusBeforeSleep = preview // comme le minuteur réel d'inactivité
            sleeper.sleep()
            verify(sleeper.asleep)
            home.homeButton()
            verify(!sleeper.asleep) // Home réveille avant de fermer l'aperçu
            tryVerify(function() { return preview.activeFocus && !sleeper.visible }, 3000)
            keyClick(Qt.Key_Escape) // panneau → centre
            compare(preview.scene, 0)
            keyClick(Qt.Key_Escape) // puis retour aux Réglages
            verify(!preview.opened && settings.activeFocus)
            settings.close()
            verify(!home.settingsMic.monitoring)
            compare(mic.observed, realObserved)
            mic.supported = false
        }

        // Micro (docs/design/micro) : E1 avant le premier flux, une fois ; l'icône et l'île de l'accueil.
        function test_9lz_micAtHome() {
            var mic = CompanionClient.mic
            mic.supported = true
            mic.introShown = false
            mic.muted = false
            home.micSeenMuted = false
            var launches = home.launchIndex
            home.launchApp(0)
            compare(home.micIntroIndex, 0)
            compare(home.launchIndex, launches)     // le jeu attend la réponse
            keyClick(Qt.Key_Escape)
            verify(!mic.introShown)
            compare(home.micIntroIndex, -1)

            // Y acquitte E1, mais ouvre les Réglages au lieu de lancer un flux.
            home.launchApp(0)
            keyClick(Qt.Key_Hangup)
            verify(mic.introShown)
            var settings = find(home, "contentFocused")
            verify(settings.opened)
            compare(settings.pages[settings.page].key, "mic")
            tryVerify(function() { return home.micPageShown })
            verify(mic.observed)
            compare(mic.monitorContext, 2)
            verify(mic.setMonitoring(true))
            home.sleeping = true
            verify(!mic.monitoring && !mic.observed)
            compare(mic.monitorContext, 0)
            home.sleeping = false
            tryVerify(function() { return home.micPageShown })
            verify(!mic.monitoring) // une réouverture ne relance jamais M'écouter
            settings.close()
            verify(!mic.observed)

            var bar = find(home, "micMuted")
            var status = find(home, "islandContentShown")
            status.notificationsAllowed = true
            verify(!bar.micMuted)
            mic.toggleMuted()
            verify(bar.micMuted)
            compare(status.notification.title, "Micro coupé")
            mic.toggleMuted()
            verify(!bar.micMuted)
            // E4 puis E5, par l'île de l'accueil.
            mic.hostReceiving = 2
            mic.changed()
            tryVerify(function() { return status.notification.title.indexOf("ne reçoit pas le micro") > 0 }, 2000)
            mic.hostReceiving = 1
            mic.changed()
            tryVerify(function() { return status.notification.title === "Micro rétabli" }, 2000) // l'île change de contenu
            home.refreshSettings()
            compare(home.settingsPages.filter(function(p) { return p.key === "mic" }).length, 1)
            mic.supported = false
            home.refreshSettings()
            // Sans PC qui reçoit le micro, la touche micro du système s'anime quand même, sans nommer de PC.
            mic.toggleMuted()
            verify(bar.micMuted)
            tryVerify(function() { return status.notification.title === "Micro coupé" && !status.notification.text }, 2000)
            mic.toggleMuted()
            verify(!bar.micMuted)
            tryVerify(function() { return status.notification.title === "Micro activé" && !status.notification.text }, 2000)
        }

        // « Ajouter un PC » (ChoixPC) : le choix du PC de la configuration ; B y referme.
        function test_9la_addAPcFromThePicker() {
            home.openHostPicker()
            var picker = find(home.Window.window.contentItem, "hosts")
            verify(picker.opened)
            while (picker.current < picker.hosts.length) keyClick(Qt.Key_Down)
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)   // « Ajouter un PC »
            var setup = find(home, "firstStep")
            verify(!picker.opened && setup.shown)
            compare(setup.step, "pc")
            tryVerify(function() { return setup.activeFocus })
            keyClick(Qt.Key_Down)                           // « Ajouter avec une adresse IP »
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            var keyboard = find(home, "masked")
            verify(keyboard.opened && !keyboard.masked)
            keyClick(Qt.Key_1); keyClick(Qt.Key_0)
            keyClick(Qt.Key_Return)
            compare(ComputerManager.added[ComputerManager.added.length - 1], "10")
            ComputerManager.computerAddCompleted(false, false)
            compare(setup.notice, "Aucun PC ne répond à cette adresse.")
            tryVerify(function() { return setup.activeFocus })
            keyClick(Qt.Key_Down)                           // « Installer Apollo et HostCompanion »
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(setup.step, "install")
            verify(setup.installQr.length > 20)             // le code QR de l'adresse
            keyClick(Qt.Key_Escape)                         // B : le choix du PC
            compare(setup.step, "pc")
            tryVerify(function() { return setup.activeFocus })
            keyClick(Qt.Key_Escape)                         // B : retour à l'accueil
            verify(!setup.shown && !home.addingHost)
            tryVerify(function() { return !screen.launching })
        }

        // Les réglages gardés sur le disque (consoleConfig).
        function config() {
            for (var i = 0; i < home.data.length; i++) if (home.data[i].category === "ConsoleUi") return home.data[i]
        }
        // Réglages › Général › « Réinitialiser la console » (appui maintenu) : PC et préférences
        // oubliés, retour à la première configuration.
        function test_9lb_resetConsoleReturnsToSetup() {
            home.refreshSettings()
            var general = home.settingsPages.find(function(p) { return p.key === "general" })
            verify(general.rows.some(function(r) { return r.key === "reset" && r.hold }))
            var forgets = CompanionClient.forgets, renewals = CompanionClient.renewals
            home.toggleFavorite()
            home.renameConsole("Console du salon")
            home.setupDone = true
            var stored = config(), erasures = SystemStatus.erasures
            for (var key in stored) if (typeof stored[key] === "string" && key !== "category" && key !== "objectName") stored[key] = "[\"trace\"]"
            stored.accent = "#6E9BFF"
            stored.reduceMotion = !stored.reduceMotion
            home.applySetting("reset", 0)
            for (key in stored) if (typeof stored[key] === "string") verify(stored[key].indexOf("trace") < 0, key)
            compare(String(stored.accent).toUpperCase(), "#F2802A")
            compare(stored.reduceMotion, false)
            compare(stored.category, "ConsoleUi")
            compare(home.consoleName, "Console de Coco")
            compare(home.profileList.length, 1)
            // Le réseau n'est coupé, et les derniers fichiers effacés, qu'une fois le PC prévenu ; un simple oubli n'efface rien.
            compare(SystemStatus.erasures, erasures + 1)
            compare(WifiSetup.forgetting, "marked")
            CompanionClient.hostForgotten()
            compare(WifiSetup.forgetting, "purged")
            compare(SystemStatus.erasures, erasures + 2)
            CompanionClient.hostForgotten()
            compare(SystemStatus.erasures, erasures + 2)
            compare(CompanionClient.forgets, forgets + 1)
            compare(CompanionClient.renewals, renewals + 1)
            compare(home.computerModel.count, 0)
            verify(!home.setupDone)
            compare(home.favoriteNames().length, 0)
            var setup = find(home, "firstStep")
            tryVerify(function() { return setup.shown && setup.step === "hello" && setup.activeFocus })
            verify(screen.launching)
            // (le PC de démo revient, pour la suite)
            home.computerModel.initialize(ComputerManager)
            home.setupDone = true
            tryVerify(function() { return !setup.shown })
        }

        // Des captures d'écran : la question d'abord ; B ou « Annuler » ne réinitialise rien.
        function test_9lb2_resetAsksBeforeErasingShots() {
            var dialog = Array.from(home.children).find(function(c) { return c.actions && c.actions.some(function(a) { return a.key === "erase" }) })
            var resets = CompanionClient.renewals
            SystemStatus.shots = true
            home.openSettings("general")
            home.applySetting("reset", 0)
            tryVerify(function() { return dialog.opened && dialog.activeFocus })
            compare(dialog.actions[dialog.focusedButton].key, "keep")
            keyClick(Qt.Key_Escape)
            verify(!dialog.opened)
            home.applySetting("reset", 0)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)
            verify(!dialog.opened)
            compare(CompanionClient.renewals, resets)
            verify(home.setupDone && SystemStatus.shots)
            // À la manette : A maintenu, B, puis de nouveau A maintenu (la ligne n'est pas restée remplie).
            home.openSettings("general")
            var list = null
            keyClick(Qt.Key_Right)                          // du menu aux lignes de Général
            tryVerify(function() {
                list = home.Window.activeFocusItem
                return list && list.rows !== undefined && list.rows.some(function(r) { return r.key === "reset" })
            })
            list.current = list.rows.findIndex(function(r) { return r.key === "reset" })
            for (var turn = 0; turn < 2; turn++) {
                keyPress(Qt.Key_Return)
                tryVerify(function() { return dialog.opened }, 5000)
                keyRelease(Qt.Key_Return)
                verify(dialog.opened)
                keyClick(Qt.Key_Escape)
                tryVerify(function() { return list.activeFocus })
            }
            home.applySetting("reset", 0)
            keyClick(Qt.Key_Return)                         // les garder
            compare(CompanionClient.renewals, resets + 1)
            verify(!home.setupDone && SystemStatus.shots)
            home.setupDone = true
            home.applySetting("reset", 0)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)  // les effacer
            compare(CompanionClient.renewals, resets + 2)
            verify(!home.setupDone && !SystemStatus.shots)
            var setup = find(home, "firstStep")
            tryVerify(function() { return setup.shown && setup.activeFocus })
            home.computerModel.initialize(ComputerManager)
            home.setupDone = true
            tryVerify(function() { return !setup.shown })
        }

        // L'accent est celui choisi (Réglages › Général) ; il ne suit plus la jaquette.
        function test_9lc_accentIsTheChosenOne() {
            function same(a, b) { return Qt.colorEqual(a, b) }
            tryVerify(function() { return same(Theme.accent, "#F2802A") }, 3000)
            keyClick(Qt.Key_Right)
            wait(100)
            verify(same(Theme.accent, "#F2802A"))           // une autre jaquette, le même accent
            home.applySetting("accent", 2)                  // bleu
            tryVerify(function() { return same(Theme.accent, "#6E9BFF") }, 3000)
            home.applySetting("accent", 0)
            keyClick(Qt.Key_Left)
        }

        // « Apparence » (Réglages › Général) : sombre par défaut, clair à la demande, appliqué tout de suite ;
        // le « Blanc » de l'accent devient l'encre en clair.
        function test_9ld_appearanceSwitchesTheme() {
            compare(Theme.light, false)
            home.applySetting("appearance", 1)
            tryVerify(function() { return Theme.light }, 3000)
            compare(home.appearance, "light")
            tryVerify(function() { return home.themeShot === null }, 3000)   // la copie du fondu est libérée
            home.applySetting("accent", 1)                  // « Noir » en clair
            tryVerify(function() { return Qt.colorEqual(Theme.accent, "#1C1C1E") }, 3000)
            home.applySetting("accent", 0)
            home.applySetting("appearance", 0)
            tryVerify(function() { return !Theme.light }, 3000)
            compare(home.appearance, "dark")
        }

        // « Graphismes allégés » : éteints par défaut. Automatique attend la première image (glMajor) et
        // demande un processeur ARM à l'OpenGL d'avant la version 3 ; Oui / Non l'emportent, COCOOS_LITE sur tout.
        function test_9le_liteGraphics() {
            var row = function() {
                home.refreshSettings()
                return home.settingsPages.find(function(p) { return p.key === "general" }).rows.find(function(r) { return r.key === "lite" })
            }
            compare(Theme.lite, false)
            home.glMajor = 2
            compare(Theme.lite, false)                      // un PC : jamais, et pas de réglage
            compare(row(), undefined)
            home.glMajor = 0
            SystemProperties.friendlyNativeArchName = "ARM64"
            compare(Theme.lite, false)                      // la première image n'est pas passée
            home.glMajor = 2
            compare(Theme.lite, true)
            home.glMajor = 3
            compare(Theme.lite, false)
            compare(row().index, 0)
            home.applySetting("lite", 1)
            compare(Theme.lite, true)
            compare(row().index, 1)
            SystemStatus.environment = { COCOOS_LITE: "0" }
            compare(Theme.lite, false)
            home.applySetting("lite", 2)
            home.glMajor = 2
            SystemStatus.environment = { COCOOS_LITE: "1" }
            compare(Theme.lite, true)
            SystemStatus.environment = {}
            compare(Theme.lite, false)
            home.applySetting("lite", 1)
            SystemProperties.friendlyNativeArchName = "x64"
            compare(Theme.lite, false)                      // réglages venus d'un Raspberry Pi : sans effet sur un PC
            home.applySetting("lite", 0)
            home.glMajor = 0
        }

        // X épingle le jeu en tête de l'étagère (la sélection le suit), puis le détache.
        // X : favori (MotionFavori) ; le jeu reste à sa place dans le carrousel, la bannière le dit.
        function test_9e_xMarksAFavoriteInPlace() {
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Right)
            var name = screen.title
            var index = screen.currentIndex
            verify(!screen.favorite)
            keyClick(Qt.Key_Menu)                           // bouton X
            compare(screen.currentIndex, index)
            compare(screen.title, name)
            verify(screen.favorite)
            verify(screen.favoriteBanner.shown && screen.favoriteBanner.added)
            keyClick(Qt.Key_Menu)
            verify(!screen.favorite)
            verify(!screen.favoriteBanner.added)
            compare(screen.currentIndex, index)
        }

        // Roulette au stick droit : elle fait défiler le carrousel, et rien quand il n'a pas la main.
        function test_9e_stickWheelTurnsTheShelfOnly() {
            verify(screen.shelf.activeFocus)
            screen.currentIndex = 1
            var index = 1
            InputStatus.stickTurned(2)
            compare(screen.currentIndex, index + 2)
            InputStatus.stickTurned(-2)
            compare(screen.currentIndex, index)
            screen.options.open()
            InputStatus.stickTurned(3)
            compare(screen.currentIndex, index)
            screen.options.close()
            tryVerify(function() { return screen.shelf.activeFocus }, 2000)
        }

        // Catégories CocoOS : Tout et Favoris toujours (Favoris vide montre son état), Apps
        // pour les utilitaires d'Apollo ; LB / RB passent de l'une à l'autre.
        function test_9e_collections() {
            compare(home.collections.slice(0, 2), ["all", "favorites"])
            compare(home.collections[home.collections.length - 1], "apps")
            InputStatus.bumperPressed(1)
            compare(home.collection, "favorites")
            verify(screen.favoritesEmpty)
            for (var i = 0; i < 4 && home.collection !== "apps"; i++) InputStatus.bumperPressed(1)
            compare(home.collection, "apps")
            compare(screen.title, "Desktop")
            compare(screen.playLabel, "Ouvrir")             // une app : « A Ouvrir »
            verify(!screen.hasDetails)                      // seule et sans fiche : l'aide tait « Parcourir » et « Plus d'infos »
            compare(screen.count, 1)
            for (i = 0; i < 4 && home.collection !== "all"; i++) InputStatus.bumperPressed(-1)
            compare(home.collection, "all")
            verify(screen.hasDetails)
            keyClick(Qt.Key_Right)
            var name = screen.title
            keyClick(Qt.Key_Menu)                           // X : épinglé
            InputStatus.bumperPressed(1)
            compare(home.collection, "favorites")
            verify(!screen.favoritesEmpty)
            compare(screen.count, 1)
            compare(screen.title, name)
            InputStatus.bumperPressed(-1)
            compare(home.collection, "all")
            compare(screen.count, 10)
            compare(screen.title, name)                     // la sélection suit le jeu
            InputStatus.bumperPressed(1)
            keyClick(Qt.Key_Menu)                           // détaché : Favoris redevient vide
            compare(home.collection, "favorites")
            verify(screen.favoritesEmpty)
            InputStatus.bumperPressed(-1)
            var index = screen.currentIndex
            InputStatus.triggerPressed(1)                   // R2 : 10 jeux, pas de saut de lettre
            compare(screen.currentIndex, index)
        }

        // Les utilitaires d'Apollo (ici « Desktop ») ne sont pas sur l'étagère.
        function test_9f_utilitiesAreNotOnTheShelf() {
            compare(home.appModel.count, 11)
            compare(screen.count, 10)
            for (var i = 0; i < 10; i++) {
                screen.currentIndex = i
                verify(screen.title !== "Desktop")
            }
        }

        // Un jeu du PC pas encore installé : en fin d'étagère, A le télécharge sans autre
        // question, puis A ouvre le menu de son téléchargement (pause, annulation).
        function test_9q_downloadAGameNotYetInstalled() {
            var lastCall = function() { return CompanionClient.downloadCalls[CompanionClient.downloadCalls.length - 1] }
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", isInstalled: false, downloadable: true, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 11)
            screen.currentIndex = 10                        // après les 10 jeux installés
            compare(screen.title, "Celeste")
            compare(screen.playLabel, "Télécharger")
            compare(screen.updateNote, "Non installé")

            keyClick(Qt.Key_Return)
            compare(lastCall(), "download:dl-1")
            verify(!screen.launching)                       // pas d'écran de lancement
            compare(screen.playLabel, "Pause / Annuler")    // dit ce que A ouvre
            compare(screen.downloadText, "Préparation…")
            compare(screen.downloadFraction, 0)             // demandé : la barre est là, le PC prépare
            verify(screen.downloadBusy)
            CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", 1, 4, "")
            tryCompare(screen, "updateNote", "Téléchargement en cours")
            compare(home.downloadFraction("dl-1"), 0.25)
            compare(screen.downloadFraction, 0.25)         // la barre suit l'avancement
            verify(screen.downloadText.indexOf("25 %") === 0)       // l'état en chiffres : « 25 % · 1 o / 4 o »
            verify(screen.downloadText.indexOf("/") > 0)
            keyClick(Qt.Key_Down)                           // la fiche dit la même chose que l'accueil
            var fiche = find(home, "uninstalling")
            tryCompare(fiche, "shown", true)
            compare(fiche.playLabel, "Pause / Annuler")
            compare(fiche.downloadFraction, 0.25)
            compare(fiche.downloadText, screen.downloadText)
            keyClick(Qt.Key_Escape)
            tryCompare(fiche, "shown", false)
            verify(!screen.downloadBusy)

            keyClick(Qt.Key_Return)                         // le menu du téléchargement
            verify(dialog("Celeste"))
            keyClick(Qt.Key_Return)                         // « Mettre en pause »
            compare(lastCall(), "pause:dl-1")
            CompanionClient.downloadStateChanged("dl-1", "PAUSED", 1, 4, "")
            tryCompare(screen, "updateNote", "Téléchargement en pause")
            compare(screen.downloadFraction, 0.25)         // en pause : la barre reste où elle est
            verify(screen.downloadText.indexOf("En pause · 25 %") === 0)
            compare(screen.playLabel, "Reprendre / Annuler")
            verify(!screen.downloadBusy)

            keyClick(Qt.Key_Return)
            verify(dialog("Celeste"))
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)  // « Annuler le téléchargement »
            verify(dialog("Annuler le téléchargement ?"))   // les fichiers seront supprimés : on confirme
            keyClick(Qt.Key_Right); holdA()
            compare(lastCall(), "cancel:dl-1")
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            tryCompare(screen, "playLabel", "Télécharger")

            // Fini sur le PC, avant que sa bibliothèque ne le sache : plus « Téléchargement ».
            CompanionClient.downloadStateChanged("dl-1", "DONE", 4, 4, "")
            compare(screen.downloadFraction, -1)           // plus de barre
            tryCompare(screen, "updateNote", "Installé — prêt dans un instant")
            compare(screen.playLabel, "")
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")

            // Installé : la vignette reste le temps que l'app arrive dans la liste du PC.
            CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", isInstalled: true, downloadable: false, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "updateNote", "Installé — prêt dans un instant")
            compare(screen.playLabel, "")
            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)
        }

        // En file d'attente sur le PC (QUEUED) : « En attente », barre vide, ni « 0 % » ni division par zéro ;
        // puis la progression. Steam du PC sur un autre compte : un dialogue qui reste, pas un toast.
        function test_9q2_downloadQueuedThenAccountMismatch() {
            var lastCall = function() { return CompanionClient.downloadCalls[CompanionClient.downloadCalls.length - 1] }
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", isInstalled: false, downloadable: true, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 11)
            screen.currentIndex = 10
            compare(screen.title, "Celeste")

            keyClick(Qt.Key_Return)
            compare(lastCall(), "download:dl-1")
            CompanionClient.downloadStateChanged("dl-1", "QUEUED", 0, 0, "")
            tryCompare(screen, "updateNote", "En attente — Steam termine d'autres téléchargements")
            compare(screen.playLabel, "Pause / Annuler")
            compare(screen.downloadText, "En attente")
            compare(home.downloadFraction("dl-1"), 0)
            compare(home.downloadPercent(home.downloads["dl-1"]), "")      // jamais « 0 % »
            compare(screen.downloadFraction, 0)            // piste vide, immobile
            verify(!screen.downloadBusy)
            keyClick(Qt.Key_Return)                         // le menu : les mêmes actions, rien pour passer en tête
            var menu = dialog("Celeste")
            verify(menu)
            compare(menu.message, "En attente : Steam termine d'autres téléchargements sur le PC.")
            compare(menu.actions.map(function(a) { return a.key }), ["pause", "cancel"])
            keyClick(Qt.Key_Escape)

            // Commencé, taille connue mais rien de reçu : 0 %, pas NaN ; taille inconnue : pas de pourcentage.
            CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", 0, 4, "")
            tryCompare(screen, "updateNote", "Téléchargement en cours")
            compare(home.downloadFraction("dl-1"), 0)
            verify(screen.downloadBusy)                    // Steam a commencé mais rien de reçu : trait mobile
            verify(screen.downloadText.indexOf("0 % · ") === 0)     // la taille totale est déjà connue
            CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", 0, 0, "")
            compare(home.downloadFraction("dl-1"), 0)
            verify(screen.downloadBusy)
            compare(screen.downloadText, "Préparation…")
            compare(home.downloadPercent(home.downloads["dl-1"]), "")
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            tryCompare(screen, "playLabel", "Télécharger")

            // Mauvais compte Steam : le PC refuse avant de toucher à Steam ; le jeu reste téléchargeable.
            keyClick(Qt.Key_Return)
            compare(lastCall(), "download:dl-1")
            CompanionClient.downloadFailed("dl-1", "STEAM_ACCOUNT_MISMATCH", { libraryAccount: "Alex", steamAccount: "Sam" })
            var mismatch = dialog("Autre compte Steam sur le PC")
            verify(mismatch)
            compare(mismatch.message, "Steam est connecté avec le compte « Sam » sur le PC. Connectez-vous avec le compte « Alex » pour télécharger ce jeu.")
            compare(screen.playLabel, "Télécharger")
            keyClick(Qt.Key_Return)                         // OK
            verify(!dialog("Autre compte Steam sur le PC"))
            compare(CompanionClient.downloadCalls.filter(function(c) { return c === "download:dl-1" }).length, 2)   // pas de nouvel essai

            // Un autre refus 409 reste un simple avis.
            keyClick(Qt.Key_Return)
            CompanionClient.downloadFailed("dl-1", "SESSION_ACTIVE", {})
            verify(!dialog("Autre compte Steam sur le PC"))
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)
        }

        // Un jeu fini de télécharger alors que la console a gardé une bibliothèque périmée (« non installé ») :
        // A ne lance pas, prévient, et redemande tout de suite la bibliothèque au lieu d'attendre.
        function test_9q3_staleLibraryIsRefreshedBeforeSayingNotInstalled() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var before = CompanionClient.libraryRefreshes
            CompanionClient.extraGames = [{ id: "stale-1", name: "Elden Ring", isInstalled: false, downloadable: false, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)
            for (var i = 0; i < screen.count && screen.title !== "Elden Ring"; i++) screen.currentIndex = i
            compare(screen.title, "Elden Ring")
            keyClick(Qt.Key_Return)
            compare(CompanionClient.libraryRefreshes, before + 1)
            verify(!screen.launching)
            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
        }

        // Désinstallé du PC alors que Moonlight liste encore son app : la vignette passe tout de suite à
        // « Télécharger », sans attendre le prochain relevé des apps.
        function test_9q4_removedGameIsOfferedForDownloadAtOnce() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            CompanionClient.extraGames = [{ id: "gone-1", name: "Elden Ring", isInstalled: false, downloadable: true, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)                 // l'app cède la place à la vignette à télécharger
            for (var i = 0; i < screen.count && screen.title !== "Elden Ring"; i++) screen.currentIndex = i
            tryCompare(screen, "playLabel", "Télécharger")
            compare(screen.updateNote.indexOf("Non installé"), 0)
            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
            tryCompare(screen, "playLabel", "")
        }

        // Téléchargé, installé, puis retiré : la vignette redevient « Télécharger » au lieu de rester sur
        // « Installé — prêt dans un instant », que ce soit retiré d'ici (UNINSTALL_STATE) ou sur le PC.
        function test_9q5_downloadedThenRemovedCanBeDownloadedAgain() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var celeste = function(installed) {
                CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", isInstalled: installed, downloadable: !installed, cover: "" }]
                CompanionClient.libraryChanged()
            }
            celeste(false)
            tryCompare(screen, "count", 11)
            screen.currentIndex = 10
            compare(screen.title, "Celeste")
            CompanionClient.downloadStateChanged("dl-1", "DONE", 4, 4, "")
            celeste(true)
            tryCompare(screen, "updateNote", "Installé — prêt dans un instant")

            celeste(false)                                  // retiré sur le PC
            tryCompare(screen, "playLabel", "Télécharger")
            compare(screen.updateNote, "Non installé")

            CompanionClient.downloadStateChanged("dl-1", "DONE", 4, 4, "")
            CompanionClient.uninstallStateChanged("dl-1", "DONE")   // retiré d'ici
            tryCompare(screen, "playLabel", "Télécharger")

            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)
        }

        // Le toast de l'accueil (Toast.qml : show, shown, text), cherché une fois.
        property var toastItem: null
        function toast() {
            if (!toastItem) toastItem = findItem(function(c) { return c.show !== undefined && c.shown !== undefined && c.text !== undefined })
            return toastItem
        }
        // Le texte du toast depuis `clear()`, ou "" s'il n'a rien dit.
        function clearToast() { toast().shown = false; toast().text = "" }
        function toastSaid() { return toast().shown ? toast().text : "" }

        // Un téléchargement qui échoue le dit en clair : CANCELLED avec `error` (WS) ou refus REST,
        // un message par code ; une annulation voulue (sans `error`) reste silencieuse.
        function test_9q6_downloadFailureSaysWhy() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", isInstalled: false, downloadable: true, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 11)
            var failures = [
                ["EPIC_NOT_LOGGED_IN", "Connectez votre compte Epic sur le PC pour télécharger Celeste."],
                ["GOG_NOT_LOGGED_IN", "Connectez votre compte GOG sur le PC pour télécharger Celeste."],
                ["NOT_ENOUGH_SPACE", "Pas assez de place sur le PC pour Celeste."],
                ["EPIC_GAME_NOT_FOUND", "Celeste n'est pas disponible sur ce compte."],
                ["GOG_GAME_NOT_AVAILABLE", "Celeste n'est pas disponible sur ce compte."],
                ["EPIC_THIRD_PARTY_STORE", "Celeste s'installe par un autre lanceur que celui d'Epic."],
                ["STEAM_BUSY", "Steam ne s'est pas fermé sur le PC."],
                ["STEAM_INSTALL_FAILED", "Le téléchargement de Celeste n'a pas pu démarrer."],
                ["SESSION_ACTIVE", "Quittez le jeu en cours avant de télécharger Celeste."],
                // (Celeste n'est pas le jeu sélectionné : A lancerait un autre jeu, on ne le propose pas)
                ["EPIC_INSTALL_FAILED", "Le téléchargement de Celeste a échoué."],
                ["UN_CODE_INCONNU", "Le téléchargement de Celeste a échoué."]
            ]
            for (var i = 0; i < failures.length; i++) {
                CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", 1, 4, "")
                clearToast()
                CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, failures[i][0])
                compare(toastSaid(), failures[i][1], failures[i][0])
                verify(!home.downloads["dl-1"])             // la vignette redevient « Télécharger »
            }

            // Annulation voulue : pas un mot.
            CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", 1, 4, "")
            clearToast()
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            compare(toastSaid(), "")
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            compare(toastSaid(), "")

            // Refus REST (le PC n'a rien commencé) : mêmes codes, et ceux du refus seulement.
            var refusals = [
                ["DOWNLOAD_BUSY", "Un autre téléchargement de ce magasin est en cours."],
                ["EPIC_UNAVAILABLE", "Le PC ne sait pas encore télécharger ce jeu."],
                ["GOG_UNAVAILABLE", "Le PC ne sait pas encore télécharger ce jeu."],
                ["STEAM_UNAVAILABLE", "Steam est introuvable sur Djinger."],
                ["EPIC_NOT_LOGGED_IN", "Connectez votre compte Epic sur le PC pour télécharger Celeste."],
                ["NOT_ENOUGH_SPACE", "Pas assez de place sur le PC pour Celeste."],
                ["SESSION_ACTIVE", "Quittez le jeu en cours avant de télécharger Celeste."],
                ["DOWNLOAD_REJECTED", "Le téléchargement de Celeste a échoué."]
            ]
            for (var j = 0; j < refusals.length; j++) {
                clearToast()
                CompanionClient.downloadFailed("dl-1", refusals[j][0], {})
                compare(toastSaid(), refusals[j][1], refusals[j][0])
            }

            // La bulle suit la sélection : A n'est proposé que sur Celeste, et plus dès qu'on la quitte.
            clearToast()
            CompanionClient.downloadFailed("dl-1", "DOWNLOAD_REJECTED", {})
            screen.currentIndex = 10
            compare(home.currentTile().name, "Celeste")
            compare(toastSaid(), "Le téléchargement de Celeste a échoué. Réessayez avec A.")
            screen.currentIndex = 0
            compare(toastSaid(), "Le téléchargement de Celeste a échoué.")
            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)
        }

        // En file chez Epic ou GOG : ce n'est pas Steam qui fait attendre, mais le PC.
        function test_9q7_queuedOnAnotherStoreNamesThePc() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", source: "epic", isInstalled: false, downloadable: true, cover: "" }]
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 11)
            screen.currentIndex = 10
            compare(screen.title, "Celeste")
            keyClick(Qt.Key_Return)
            CompanionClient.downloadStateChanged("dl-1", "QUEUED", 0, 0, "")
            tryCompare(screen, "updateNote", "En attente — le PC termine d'autres téléchargements")
            keyClick(Qt.Key_Return)
            var menu = dialog("Celeste")
            verify(menu)
            compare(menu.message, "En attente : le PC termine d'autres téléchargements.")
            keyClick(Qt.Key_Escape)
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            CompanionClient.extraGames = [{ id: "dl-1", name: "Celeste", source: "steam", isInstalled: false, downloadable: true, cover: "" }]
            CompanionClient.libraryChanged()
            CompanionClient.downloadStateChanged("dl-1", "QUEUED", 0, 0, "")
            tryCompare(screen, "updateNote", "En attente — Steam termine d'autres téléchargements")
            CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, "")
            CompanionClient.extraGames = []
            CompanionClient.libraryChanged()
            tryCompare(screen, "count", 10)
        }

        // Une désinstallation refusée dit pourquoi (par code).
        function test_9q8_uninstallRefusalSaysWhy() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var refusals = [
                ["NOT_UNINSTALLABLE", "Elden Ring ne peut pas être désinstallé depuis la console (fermez le lanceur Epic sur le PC, ou le jeu est protégé)."],
                ["DOWNLOAD_BUSY", "Attendez la fin du téléchargement en cours."],
                ["SESSION_ACTIVE", "Quittez Elden Ring avant de le désinstaller."],
                ["STEAM_UNAVAILABLE", "Steam est introuvable sur Djinger."],
                ["UNINSTALL_REJECTED", "La désinstallation de Elden Ring a échoué."]
            ]
            for (var i = 0; i < refusals.length; i++) {
                home.setUninstall("game-1", "UNINSTALLING")
                clearToast()
                CompanionClient.uninstallFailed("game-1", refusals[i][0])
                compare(toastSaid(), refusals[i][1], refusals[i][0])
                verify(!home.uninstalls["game-1"])          // plus « en cours »
            }
        }

        // Le PC ne confirme jamais (Companion redémarré, connexion coupée) : au bout du délai, la console
        // cesse d'attendre et le dit ; une confirmation à temps ne dit rien de tel.
        function test_9q9_uninstallNeverConfirmedTimesOut() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            compare(home.uninstallTimeoutMs, 20 * 60000)
            home.uninstallTimeoutMs = 300
            home.setUninstall("game-1", "UNINSTALLING")
            clearToast()
            verify(home.uninstalls["game-1"])
            tryVerify(function() { return !home.uninstalls["game-1"] }, 3000)
            compare(toastSaid(), "Le PC n'a pas confirmé la désinstallation de Elden Ring.")

            home.setUninstall("game-1", "UNINSTALLING")
            CompanionClient.uninstallStateChanged("game-1", "FAILED")
            clearToast()
            wait(900)
            compare(toastSaid(), "")                        // déjà réglé : le minuteur n'a plus rien à dire
            home.uninstallTimeoutMs = 20 * 60000
        }

        // Bas sur un jeu : sa fiche sur le même fond (la jaquette glisse à gauche) ; B, ou haut
        // une fois en haut, la referme. Tout en bas, « Gérer le jeu » → « Désinstaller du PC » →
        // confirmation → le PC.
        function test_9r_gamePageAndUninstall() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            var page = find(home, "uninstalling")
            // Elden Ring porte la fiche de démo ; sa place dépend des tests précédents (récents).
            for (var j = 0; j < screen.count && screen.title !== "Elden Ring"; j++) screen.currentIndex = j
            compare(screen.title, "Elden Ring")
            keyClick(Qt.Key_Down)
            tryCompare(page, "shown", true)
            verify(screen.detailOpen)                       // la fiche CocoOS : la jaquette part à gauche
            compare(page.facts, "Action · RPG · 2022 · PEGI 16 · 49,7 Go")
            compare(page.credits, "FromSoftware · Bandai Namco")
            compare(page.description.indexOf("Lève-toi, Sans-éclat"), 0)
            verify(page.manageable)
            keyClick(Qt.Key_Escape)                         // B
            tryCompare(page, "shown", false)
            verify(!screen.detailOpen)
            compare(screen.title, "Elden Ring")

            keyClick(Qt.Key_Down)
            tryCompare(page, "shown", true)
            wait(1800)                                      // (la fiche est entrée : le titre de l'accueil est effacé)
            keyClick(Qt.Key_Up)                             // déjà en haut : on referme
            tryCompare(page, "shown", false)
            wait(150)                                       // le titre de l'accueil attend que la fiche soit partie
            compare(screen.hero.opacity, 0)
            tryCompare(screen.hero, "opacity", 1, 2000)

            keyClick(Qt.Key_Down)
            tryCompare(page, "shown", true)
            for (var i = 0; i < 40 && !page.onButton; i++) keyClick(Qt.Key_Down)   // la description défile…
            verify(page.onButton)                           // …puis le bouton
            keyClick(Qt.Key_Return)
            var menu = dialog("Elden Ring")
            verify(menu)
            compare(menu.labels, ["Changer la jaquette", "Changer le fond", "Masquer ce jeu", "Désinstaller du PC"])
            for (var k = 0; k < 3; k++) keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            verify(dialog("Désinstaller Elden Ring ?"))
            keyClick(Qt.Key_Right); holdA()                 // confirmer : A maintenu
            compare(CompanionClient.uninstallCalls[CompanionClient.uninstallCalls.length - 1], "game-1")
            verify(page.uninstalling)
            verify(page.shown)                              // la fiche reste ouverte pendant le travail du PC
            CompanionClient.uninstallStateChanged("game-1", "DONE")
            tryCompare(page, "shown", false)
            verify(!page.uninstalling)
        }

        // « Gérer le jeu » : le fond, parmi les images du PC (aperçus, l'actuelle d'abord), puis
        // « Masquer ce jeu » (hors du carrousel ; Réglages › Général, maintenu, le réaffiche).
        function test_9r_gamePageArtAndHide() {
            CompanionClient.paired = true
            CompanionClient.eventsConnected = true
            CompanionClient.artCalls = []
            CompanionClient.artPreview = Qt.resolvedUrl("art/elden.jpg")
            var page = find(home, "uninstalling")
            var picker = find(home, "previews")
            for (var j = 0; j < screen.count && screen.title !== "Elden Ring"; j++) screen.currentIndex = j
            keyClick(Qt.Key_Down)
            tryCompare(page, "shown", true)
            for (var i = 0; i < 40 && !page.onButton; i++) keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)  // « Changer le fond »
            tryVerify(function() { return picker.opened && picker.activeFocus }, 1000)
            compare(picker.kind, "bg")
            compare(picker.previews.length, 3)
            verify(picker.previews.every(function(u) { return u !== "" }))   // aperçus arrivés
            keyClick(Qt.Key_Return)                         // l'actuelle : rien ne change
            verify(!picker.opened)
            compare(CompanionClient.artCalls.length, 0)
            tryVerify(function() { return page.activeFocus || page.onButton }, 1000)

            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)
            tryVerify(function() { return picker.opened }, 1000)
            keyClick(Qt.Key_Right); keyClick(Qt.Key_Return)
            compare(CompanionClient.artCalls, ["game-1:-1:1"])
            verify(picker.busy)
            CompanionClient.artChosen("game-1", true)
            verify(!picker.opened)

            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Down); keyClick(Qt.Key_Return)   // « Masquer ce jeu »
            tryCompare(page, "shown", false)
            for (var n = 0; n < screen.count; n++) {
                screen.currentIndex = n
                verify(screen.title !== "Elden Ring")
            }
            home.applySetting("hidden", 0)                  // « Réafficher les jeux masqués », maintenu
            var back = false
            for (var m = 0; m < screen.count && !back; m++) { screen.currentIndex = m; back = screen.title === "Elden Ring" }
            verify(back)
        }

        // Sans fiche Companion (console non appairée) : bas reste une butée.
        function test_9s_noGamePageWithoutCompanion() {
            CompanionClient.paired = false
            var page = find(home, "uninstalling")
            var saved = CompanionClient.details
            CompanionClient.details = ({})
            home.companionGames = ({})
            keyClick(Qt.Key_Down)
            wait(100)
            verify(!page.shown)
            CompanionClient.details = saved
            CompanionClient.libraryChanged()
        }

        // Débit au curseur : maintenu, le pas accélère (1, 2, puis 5) avec un arrêt sur
        // chaque cran marqué ; en bout de course, la butée élastique, comme une valeur au
        // bout de sa liste. Les valeurs numériques roulent, les autres glissent.
        function test_9t_bitrateSliderAndRubber() {
            var p = StreamingPreferences, sheet = screen.options
            home.applyOption("streamProfile", 4)            // Manuel
            p.width = 1920; p.height = 1080; p.fps = 30
            p.autoAdjustBitrate = false; p.bitrateKbps = 30000
            home.refreshOptions()
            compare(sheet.list.numberParts("40 %").n, 40)
            compare(sheet.list.numberParts("40 %").suffix, " %")
            compare(sheet.list.numberParts("120").n, 120)
            compare(sheet.list.numberParts("Natif 2560×1600"), null)

            var values = []
            var record = function(key, value) { if (key === "rate") values.push([Date.now(), value]) }
            sheet.changed.connect(record)
            home.applyOption("advanced", 1)
            keyClick(Qt.Key_Hangup)
            goTo("rate")
            keyPress(Qt.Key_Right)
            tryVerify(function() { return p.bitrateKbps >= 75000 }, 8000)
            keyRelease(Qt.Key_Right)
            sheet.changed.disconnect(record)
            var steps = values.map(function(v, i) { return v[1] - (i > 0 ? values[i - 1][1] : 30) })
            compare(steps[0], 1)
            verify(steps.indexOf(2) > 0 && steps.lastIndexOf(5) > steps.indexOf(2), "pas : " + steps)
            var at40 = values.findIndex(function(v) { return v[1] === 40 })
            verify(at40 > 0, "arrêt sur 40 : " + values.map(function(v) { return v[1] }))
            verify(values[at40 + 1][0] - values[at40][0] >= Theme.sliderStopHold - 30, "arrêté sur 40")
            verify(sheet.list.pulseStop === 40 || sheet.list.pulseStop === 80, "un cran franchi pulse")

            // À la souris : la poignée suit le pointeur, accrochée à un cran proche ; au-delà
            // du bout, la butée s'étire, et revient au relâché.
            var slider = function() { return screen.optionRows[sheet.current] }
            var track = 384, at = function(mbps) { return track * (mbps - 5) / 145 }
            sheet.list.dragTo(slider(), at(39), track)
            compare(p.bitrateKbps, 40000)                   // 39 : accroché au cran 40
            sheet.list.dragTo(slider(), at(66), track)
            compare(p.bitrateKbps, 66000)
            sheet.list.dragTo(slider(), track + Theme.sliderDragSpan, track)
            compare(p.bitrateKbps, 150000)
            compare(sheet.list.rubberX, Theme.sliderDragRubber / 2)
            sheet.list.dragEnd()
            tryCompare(sheet.list, "rubberX", 0, 1500)
            var area = null                                 // et un vrai clic, au milieu de la piste
            var walk = function(from) {
                for (var c of kids(from)) {
                    if (area) break
                    if (c.preventStealing === true && c.enabled && c.visible) area = c
                    else walk(c)
                }
            }
            walk(sheet)
            verify(area)
            mouseClick(area, area.width / 2, area.height / 2)
            compare(p.bitrateKbps, 78000)                   // (5 + 150) / 2, arrondi

            p.bitrateKbps = 150000; home.refreshOptions()
            keyClick(Qt.Key_Right)                          // au bout : la butée
            compare(p.bitrateKbps, 150000)
            tryVerify(function() { return sheet.list.rubberX > 0 }, 300)
            tryCompare(sheet.list, "rubberX", 0, 1500)
            goTo("fps")                                     // images par seconde, déjà à 30
            keyClick(Qt.Key_Left)
            compare(p.fps, 30)
            tryVerify(function() { return sheet.list.rubberX < 0 }, 300)
            tryCompare(sheet.list, "rubberX", 0, 1500)
            keyClick(Qt.Key_Escape)
        }

        // Changer une valeur ne fait pas bouger la pastille des onglets (les lignes sont
        // reconstruites à chaque changement, pas les onglets).
        function test_9u_tabUnderlineStaysWhenAValueChanges() {
            keyClick(Qt.Key_Hangup)
            keyClick(Qt.Key_PageDown)                       // onglet Console
            var pill = screen.options.tabPill
            wait(800)                                       // posée sur « Console »
            var left = pill.x, moved = 0
            verify(left > 0)
            var watch = function() { moved = Math.max(moved, Math.abs(pill.x - left)) }
            pill.xChanged.connect(watch)
            keyClick(Qt.Key_Down); keyClick(Qt.Key_Left)    // volume : -1 %
            wait(600)
            pill.xChanged.disconnect(watch)
            compare(moved, 0)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Escape)
        }

        // Profils de flux : sous un profil automatique, le lancement prend ce qu'il choisit
        // pour cet écran et ce réseau, sans rien enregistrer ; un réseau mauvais retire deux
        // paliers (la note le dit) ; toucher un réglage du lancement passe en Manuel, à partir
        // de ce que le profil choisissait.
        function test_9v_streamProfiles() {
            var p = StreamingPreferences
            var row = function(key) { return home.optionTabs[0].rows.find(function(r) { return r.key === key }) }
            var shown = function(key) { return row(key).options[row(key).index] }
            home.applyOption("streamProfile", 1)            // Équilibré
            p.width = 1920; p.height = 1080; p.fps = 60; p.bitrateKbps = 30000; p.autoAdjustBitrate = false
            home.refreshOptions()
            compare(shown("streamProfile"), "Équilibré")
            var chosen = Profiles.launchSettings("balanced", home.profileContext())
            compare(row("streamProfile").stats[0].value, chosen.height + "p")
            compare(row("streamProfile").stats[3].value, "Équilibre")
            verify(row("res").auto && row("fps").auto && row("rate").auto)
            verify(row("rateAuto").hidden)                  // le profil choisit le débit

            var saves = p.saves
            home.applyGameProfile("")                       // au lancement
            compare([p.width, p.height, p.fps, p.bitrateKbps], [chosen.width, chosen.height, chosen.fps, chosen.bitrateKbps])
            compare(p.saves, saves)                         // rien d'enregistré
            home.restoreCommonSettings()                    // au retour
            compare([p.width, p.height, p.fps, p.bitrateKbps], [1920, 1080, 60, 30000])

            SystemStatus.latencyMs = 90                     // réseau mauvais
            home.refreshOptions()
            compare(row("streamProfile").footnote, "Réseau faible : le profil descend automatiquement de deux crans.")
            SystemStatus.latencyMs = 9
            home.refreshOptions()
            compare(row("streamProfile").footnote, "")

            home.applyOption("advanced", 1)
            keyClick(Qt.Key_Hangup)                         // toucher la définition : Manuel
            goTo("res")
            var before = shown("res")
            keyClick(row("res").index > 0 ? Qt.Key_Left : Qt.Key_Right)   // (vers une autre définition)
            compare(shown("streamProfile"), "Manuel")
            verify(!row("res").auto)
            verify(shown("res") !== before)
            verify(!row("rateAuto").hidden)                 // en Manuel, le débit automatique revient
            compare(p.fps, chosen.fps)                      // le reste vient du profil
            keyClick(Qt.Key_Escape)
        }

        // Réglages avancés : allumés, les lignes avancées apparaissent en cascade, du haut vers le
        // bas ; éteints, elles s'effacent du bas vers le haut.
        function test_9w_advancedSettingsUnfoldInCascade() {
            home.applyOption("advanced", 0)
            keyClick(Qt.Key_Hangup)
            var sheet = screen.options
            var line = function(key) {
                var found = null
                var walk = function(from) {
                    for (var c of kids(from)) {
                        if (found) break
                        if (c.row !== undefined && c.focused !== undefined && c.row.key === key) found = c
                        else walk(c)
                    }
                }
                walk(sheet)
                return found
            }
            var first = line("res"), last = line("hdr")
            verify(first && last)
            compare(first.opacity, 0)
            goTo("advanced")
            keyClick(Qt.Key_Return)                         // A : allumés
            tryVerify(function() { return first.opacity > 0.5 }, 1000)
            verify(last.opacity < first.opacity, "en cascade : la dernière après la première")
            tryCompare(last, "opacity", 1, 1500)
            keyClick(Qt.Key_Return)                         // éteints
            tryVerify(function() { return last.opacity < 0.5 }, 1000)
            verify(first.opacity > last.opacity, "du bas vers le haut")
            tryCompare(first, "opacity", 0, 1500)
            keyClick(Qt.Key_Escape)
        }

        // Manuel n'est proposé qu'avec les réglages avancés ; les éteindre sous Manuel ramène au
        // profil par défaut.
        function test_9x_manualOnlyWithAdvancedSettings() {
            var row = function() { return fluxRow("streamProfile") }
            var shown = function() { return row().options[row().index] }
            home.applyOption("advanced", 0)
            home.applyOption("streamProfile", 3)            // Éco, la dernière case visible
            compare(row().hiddenOptions, [4])
            keyClick(Qt.Key_Hangup)
            goTo("streamProfile")
            keyClick(Qt.Key_Right)                          // pas de Manuel au bout : la butée
            compare(shown(), "Éco")
            home.applyOption("advanced", 1)
            compare(row().hiddenOptions, [])
            keyClick(Qt.Key_Right)
            compare(shown(), "Manuel")
            home.applyOption("advanced", 0)                 // éteints sous Manuel
            compare(shown(), "Équilibré")
            compare(row().hiddenOptions, [4])
            keyClick(Qt.Key_Escape)
        }

        // Une partie en cours : haut amène la manette aux boutons du héros (Reprendre, Quitter) ;
        // Quitter se tient jusqu'au bout ; bas la rend à l'étagère, la fin de la partie aussi.
        // Le PC a fermé le jeu : Apollo le dit « en cours » jusqu'à son prochain relevé. L'accueil
        // ne le propose plus (ni reprise ni « un jeu est déjà en cours ») ; un flux quitté en
        // gardant le jeu, lui, propose toujours de le reprendre.
        function test_9y_gameClosedByThePcIsNotOffered() {
            var apps = home.appModel, tile = home.currentTile()
            apps.setProperty(tile.appIndex, "running", true)
            apps.runningName = tile.name
            apps.runningAppId = 100 + tile.appIndex
            verify(screen.running)

            InputStatus.streamExit = "home"             // quitté d'ici : le jeu tourne encore
            home.streamStarted = true
            home.returnedHome()
            compare(home.runningGame, tile.name)

            InputStatus.streamExit = "gone"
            home.streamStarted = true
            home.returnedHome()
            compare(home.runningGame, "")
            verify(!screen.running)
            compare(home.runningName(), "")
            compare(home.runningId(), 0)
            compare(home.reconnectTries, 0)

            home.closedGame = ""                        // (délai passé : le PC fait de nouveau foi)
            compare(home.runningGame, tile.name)
            apps.setProperty(tile.appIndex, "running", false)
            apps.runningName = ""
            apps.runningAppId = 0
            tryCompare(curtain, "visible", false, 3000)
            home.homeGuardUntil = 0
        }

        function test_9y_resumeAndQuitButtons() {
            var apps = home.appModel, tile = home.currentTile(), hero = screen.hero
            keyClick(Qt.Key_Up)                             // pas de partie : la barre haute
            verify(!screen.heroFocused && screen.statusBar.activeFocus)
            keyClick(Qt.Key_Down)
            verify(!screen.statusFocused && screen.shelf.activeFocus)
            apps.setProperty(tile.appIndex, "running", true)
            apps.runningName = tile.name
            verify(screen.running)
            keyClick(Qt.Key_Up)
            verify(screen.heroFocused && hero.activeFocus)
            compare(hero.selected, 0)                       // Reprendre d'abord
            keyClick(Qt.Key_Right)
            compare(hero.selected, 1)
            var quits = apps.quits
            keyClick(Qt.Key_Return)                         // appui bref : rien
            compare(apps.quits, quits)
            holdA()
            compare(apps.quits, quits + 1)
            // Quitté : le jeu compte pour fermé (closedGame), Reprendre / Quitter s'en vont et la
            // manette revient à l'étagère, sans attendre que le PC confirme.
            tryVerify(function() { return !screen.running && !screen.heroFocused }, 1000)
            keyClick(Qt.Key_Right)                          // l'étagère a bien la manette
            compare(screen.currentIndex, 1)
            apps.setProperty(tile.appIndex, "running", false)
            apps.runningName = ""
            home.closedGame = ""
        }

        // Barre haute : haut depuis l'étagère (ou le héros) donne la manette à ses icônes
        // (Wi-Fi, batterie, réglages) ; l'icône choisie ouvre sa fiche, A agit : réglages →
        // options sur l'onglet Console, Wi-Fi → Réglages › Wi-Fi ; bas ou B la rendent.
        // L'engrenage (ajout demandé par Coco) est la dernière icône ; A y ouvre les Réglages plein écran.
        function test_9y_statusBarIcons() {
            var bar = screen.statusBar
            var settings = find(home, "contentFocused")
            keyClick(Qt.Key_Up)
            verify(bar.activeFocus)
            compare(bar.keys[bar.keys.length - 1], "settings")
            // (la barre retient l'icône choisie la dernière fois : aller au bout)
            for (var i = 0; i < bar.keys.length; i++) keyClick(Qt.Key_Right)
            compare(bar.selected, "settings")
            compare(bar.cardKey, "settings")
            keyClick(Qt.Key_Return)
            tryVerify(function() { return settings.opened })
            settings.close()
            tryVerify(function() { return !screen.panelOpen })
            if (!bar.activeFocus) keyClick(Qt.Key_Up)
            verify(bar.activeFocus)
            keyClick(Qt.Key_Left)
            compare(bar.cardKey, "battery")
            keyClick(Qt.Key_Return)                         // la batterie n'a rien à faire
            verify(!screen.options.opened && !screen.panelOpen)
            keyClick(Qt.Key_Left)
            compare(bar.cardKey, "wifi")
            var scans = WifiSetup.scans
            keyClick(Qt.Key_Return)                         // Réglages › Wi-Fi
            compare(WifiSetup.scans, scans + 1)
            verify(screen.panelOpen)
            compare(bar.cardKey, "")                        // fiches masquées sous un panneau
            keyClick(Qt.Key_Escape)                         // B : au menu des réglages…
            keyClick(Qt.Key_Escape)                         // …puis refermés
            tryVerify(function() { return !screen.panelOpen && bar.activeFocus })
            keyClick(Qt.Key_Escape)                         // B rend la manette à l'étagère
            verify(screen.shelf.activeFocus)
            compare(bar.cardKey, "")
        }

        // L'île de la barre haute s'élargit par-dessus les catégories (retour de Coco, 2026-11-04).
        function test_9y_islandAboveTabs() {
            var bar = screen.statusBar
            var tabs = find(screen, "labels")
            verify(tabs)
            compare(tabs.parent, bar.parent)
            verify(bar.z > tabs.z)
        }

        // « ≡ Rechercher » de l'aide de l'accueil : cliqué, il ouvre la recherche (comme Start).
        function test_9y_helpOpensSearch() {
            var help = find(home, "searchRequested")
            verify(help)
            var search = find(home, "games")
            help.searchRequested()
            tryVerify(function() { return search.opened })
            search.close()
            tryVerify(function() { return !screen.panelOpen })
        }

        // Régressions audit : le lancement reste lié au PC et au jeu demandés.
        function test_9x_auditHostOfflineDuringLaunch() {
            var pc = home.computerModel, before = stackView.pushes
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            home.launchApp(home.currentTile().appIndex)
            pc.setProperty(0, "online", false)
            tryVerify(function() { return launchScreen.failed })
            compare(home.launchIndex, -1)
            compare(stackView.pushes, before)
            verify(launchScreen.errorTitle.indexOf("Djinger") >= 0)
            home.endLaunch()
            pc.setProperty(0, "online", true)
        }

        function test_9x_auditChangedAppCannotStart() {
            var apps = home.appModel, index = home.currentTile().appIndex
            var oldId = apps.get(index).appid, before = stackView.pushes
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            home.launchApp(index)
            apps.setProperty(index, "appid", oldId + 10000)
            wait(0)
            home.launchOpened = true; home.launchReady = true
            home.maybeStartStream()
            verify(launchScreen.failed)
            compare(stackView.pushes, before)
            home.retryLaunch() // le jeu original a disparu : l'erreur reste fermable par B
            verify(launchScreen.failed)
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 2000)
            apps.setProperty(index, "appid", oldId)
        }

        function test_9x_auditModelChangedDuringLaunch() {
            var oldModel = home.appModel, before = stackView.pushes
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            home.launchApp(home.currentTile().appIndex)
            home.rebuildAppModel()
            verify(home.appModel !== oldModel)
            home.pickActiveComputer()
            verify(launchScreen.failed)
            compare(home.launchIndex, -1)
            compare(stackView.pushes, before)
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 2000)
        }

        function test_9x_auditUpdateDialogClosedOnFailure() {
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            home.launchApp(home.currentTile().appIndex)
            CompanionClient.updateRequired("s", "game-0", 100)
            verify(updateDialog.opened)
            wait(Theme.launchPress + 50)
            verify(updateDialog.activeFocus)
            var answers = CompanionClient.updateAnswers.length
            home.launchFailed("erreur")
            verify(!updateDialog.opened && launchScreen.failed)
            compare(CompanionClient.updateAnswers.length, answers)
            home.endLaunch()
        }

        function test_9x_auditVolumeHudDoesNotSaveStream() {
            home.refreshOptions()
            var saves = StreamingPreferences.saves
            SystemStatus.setVolume(35)
            home.applyOption("volumeHud", 0)
            compare(StreamingPreferences.saves, saves)
            compare(find(home, "bumpRight").level, 0.35)
        }

        function test_9x_auditCompetitiveRefreshRate() {
            var oldRefresh = SystemStatus.refreshRate
            var p = StreamingPreferences
            var row = function(key) { return home.optionTabs[0].rows.find(function(r) { return r.key === key }) }
            SystemStatus.refreshRate = 50
            home.applyOption("streamProfile", 0)            // Compétitif
            home.refreshOptions()
            compare(home.profileContext().refresh, 50)
            var chosen = Profiles.launchSettings("competitive", home.profileContext())
            compare(chosen.fps, 50)
            compare(row("streamProfile").stats[1].value, "50")
            var saves = p.saves
            home.applyGameProfile("")
            compare(p.fps, 50)
            compare(p.saves, saves)
            home.restoreCommonSettings()
            SystemStatus.refreshRate = oldRefresh
            home.refreshOptions()
        }

        // En dernier : l'hôte du faux modèle est supprimé.
        function test_9z_forgettingThePcForgetsTheCompanionToo() {
            var forgets = CompanionClient.forgets
            keyClick(Qt.Key_Hangup)
            for (var i = 0; i < screen.optionRows.length; i++) keyClick(Qt.Key_Down)   // jusqu'à « Oublier ce PC »
            holdA()
            compare(CompanionClient.forgets, forgets + 1)
            compare(home.computerModel.count, 0)
        }

        // --- SUITE-Q2 (nommés avant 9z : celui-ci supprime l'hôte du faux modèle) ---

        // LOG-04 : sous une couche supérieure (ici les réglages), la touche power n'ouvre ni le menu
        // d'alimentation ni la veille ; elle reste utilisable à l'accueil (test_9i_powerKey).
        function test_9y_q2_powerKeyIgnoredUnderALayer() {
            var power = find(home, "holdDone")
            var settings = find(home, "contentFocused")
            home.openSettings("wifi")
            verify(settings.opened)
            SystemStatus.lastPower = ""
            InputStatus.powerKey(true)
            verify(!power.holding)
            InputStatus.powerKey(false)
            verify(!power.opened)
            verify(!screen.napping)
            compare(SystemStatus.lastPower, "")
            keyClick(Qt.Key_Escape)
            tryVerify(function() { return !settings.opened })
        }

        // LOG-04 : la veille par la console rend le focus à l'élément qui l'avait (les réglages),
        // pas à l'accueil.
        function test_9y_q2_wakeGivesTheFocusBack() {
            var settings = find(home, "contentFocused")
            home.openSettings("wifi")
            verify(settings.opened)
            tryVerify(function() { return settings.activeFocus && home.Window.activeFocusItem.visible })
            home.sleepConsole()
            verify(screen.napping)
            home.wakeConsole()
            verify(!screen.napping)
            verify(settings.activeFocus)
            keyClick(Qt.Key_Escape)
            tryVerify(function() { return !settings.opened })
        }

        // Résidu de 43aff67f : le repli de réveil ne lit pas l'horloge civile. Une heure corrigée vers
        // le passé pendant la veille ne doit pas prolonger le refus de réveil manuel.
        function test_9y_q2_wakeFallbackIgnoresTheWallClock() {
            home.sleepConsole()
            verify(screen.napping)
            if (home.sleepAt !== undefined) home.sleepAt = Date.now() + 3600000   // l'horloge recule d'une heure
            tryCompare(SystemStatus, "lastPower", "suspend", Theme.sleepAfter + 1000)   // la veille n'a pas eu lieu
            InputStatus.activity()
            verify(!screen.napping)
        }

        // Résidu de d86f9d76 : logind accepte l'extinction mais rien ne se passe (aucun powerFailed) :
        // le rideau de sortie de jeu se lève au bout du délai de garde.
        function test_9y_q2_curtainLiftsWhenPowerOffDoesNothing() {
            SystemStatus.lastPower = ""
            curtain.cover()
            InputStatus.streamExit = "poweroff"
            home.streamStarted = true
            home.returnedHome()
            compare(SystemStatus.lastPower, "poweroff")
            verify(curtain.covering)
            tryCompare(curtain, "covering", false, Theme.shutdownFallback + 3000)
            home.homeGuardUntil = 0
        }

        // Résidu de 4784a2c4 : PC en ligne, bibliothèque vide passé le délai : « Aucun jeu », pas un chargement.
        function test_9y_q2_emptyLibraryIsSaidSo() {
            var search = find(home, "canWake")
            home.appModel.clear()
            tryVerify(function() { return search.shown })
            compare(search.title, "Chargement de vos jeux")
            verify(search.busy)
            home.libraryGrace = true
            compare(search.title, "Aucun jeu sur ce PC")
            verify(!search.busy)
            // A « Rechercher à nouveau » : le PC relit sa bibliothèque, l'écran redit « Chargement ».
            compare(search.hints[0].label, "Rechercher à nouveau")
            tryVerify(function() { return search.activeFocus })
            var refreshes = CompanionClient.libraryRefreshes
            keyClick(Qt.Key_Return)
            compare(CompanionClient.libraryRefreshes, refreshes + 1)
            compare(search.title, "Chargement de vos jeux")
            home.rebuildAppModel()
            tryCompare(screen, "count", 10)
            verify(!home.libraryGrace)
        }

        // VIS-B-5 : sans réseau listé, Réglages › Wi-Fi le dit au lieu de rester vide.
        function test_9y_q2_wifiPageSaysNoNetwork() {
            var nets = WifiSetup.networks, current = WifiSetup.currentNetwork
            var rowsOf = function() { return home.settingsPages.find(function(p) { return p.key === "wifi" }).rows }
            WifiSetup.currentNetwork = ""
            WifiSetup.networks = []
            WifiSetup.scanning = true
            home.refreshSettings()
            compare(rowsOf().length, 1)
            compare(rowsOf()[0].label, "Recherche des réseaux…")
            verify(!rowsOf()[0].action)
            WifiSetup.scanning = false
            home.refreshSettings()
            compare(rowsOf()[0].label, "Aucun réseau trouvé")
            // (la ligne ne fait que dire : la page ne prend pas la manette, le menu la garde)
            verify(rowsOf()[0].inert)
            var settings = find(home, "contentFocused")
            home.openSettings("wifi")
            settings.focusContent(true)
            verify(!settings.contentFocused)
            settings.close()
            WifiSetup.networks = nets
            WifiSetup.currentNetwork = current
            home.refreshSettings()
            verify(rowsOf().every(function(r) { return r.key !== "none" }))
        }
        // Les lignes d'information (Nom, Version, Batterie) ne prennent pas le focus ; une page qui
        // n'a que ça (Batterie) ne prend pas la manette.
        function test_9y_q3_infoRowsNotFocused() {
            var settings = find(home, "contentFocused")
            home.openSettings("battery")
            settings.focusContent(true)
            verify(!settings.contentFocused)
            home.openSettings("general")
            settings.focusContent(true)
            verify(settings.contentFocused)
            var seen = [settings.content.currentRow.key]
            for (var i = 0; i < 8; i++) {
                keyClick(Qt.Key_Down)
                seen.push(settings.content.currentRow.key)
            }
            verify(seen.indexOf("name") >= 0 && seen.indexOf("about:version") < 0)
            compare(seen[seen.length - 1], "reset")
            settings.close()
        }
        // Autre rubrique : l'ancienne page reste le temps d'être photographiée (puis s'efface), la
        // nouvelle suit ; entrer dans la page la fait venir aussitôt.
        function test_9y_q4_pageChangeWaitsForThePhoto() {
            var settings = find(home, "contentFocused")
            home.openSettings("general")
            wait(Theme.setPageFade + 100)                   // (la page est entrée)
            settings.menu.current = settings.menu.current - 1
            verify(settings.shownPage !== settings.page)    // l'ancienne, le temps de la photo
            tryCompare(settings, "shownPage", settings.page)
            wait(Theme.setPageFade + 100)
            settings.menu.current = settings.menu.current + 1
            settings.focusContent(true)
            compare(settings.shownPage, settings.page)      // entrer : la page est là
            compare(settings.content.currentRow.key, "appearance")
            settings.close()
        }

        // --- Lot SUITE-Q1 (avant test_9z, qui supprime le PC) ---
        // Le PC du faux modèle remis seul, actif.
        function q1RestoreDjinger() {
            var pc = home.computerModel
            pc.insert(0, { uuid: "uuid-Djinger", name: "Djinger", online: true, paired: true, statusUnknown: false, wakeable: true })
            while (pc.count > 1) pc.remove(1)
            home.pickActiveComputer()
            compare(home.activeHostName, "Djinger")
            tryCompare(screen, "count", 10)
        }

        // LOG-01 : « Oublier ce PC » sur le PC actif ; l'autre glisse au même index. L'étagère
        // et le lancement suivant passent par un modèle reconstruit pour lui.
        function test_9y_q1ForgetActivePcRebuildsTheShelf() {
            var pc = home.computerModel
            pc.append({ uuid: "uuid-Salon", name: "Salon", online: true, paired: true, statusUnknown: false, wakeable: true })
            home.pickActiveComputer()
            compare(home.activeHostName, "Djinger")
            var oldModel = home.appModel
            home.forgetHost()
            tryCompare(home, "activeHostName", "Salon")
            compare(home.activeComputerIndex, 0)
            verify(home.appModel !== null && home.appModel !== oldModel)
            tryCompare(screen, "count", 10)
            ignoreWarning(/.*/)                     // StreamSegue.qml n'existe pas dans le harnais
            home.launchApp(home.currentTile().appIndex)
            tryVerify(function() { return home.appModel.lastSession !== null }, 3000)
            compare(home.launchHost, "Salon")
            home.appModel.lastSession.sessionFinished(0)
            tryCompare(launchScreen, "active", false, 2000)
            q1RestoreDjinger()
        }

        // LOG-02 : le PC disparaît pendant un lancement Companion ; le READY tardif ne démarre
        // aucun flux, l'échec se ferme par B.
        function test_9y_q1PcForgottenDuringALaunch() {
            var pc = home.computerModel, before = stackView.pushes
            pc.append({ uuid: "uuid-Salon", name: "Salon", online: true, paired: true, statusUnknown: false, wakeable: true })
            home.pickActiveComputer()
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            home.launchApp(home.currentTile().appIndex)
            tryCompare(launchScreen, "active", true, 1000)
            var launchModel = home.launchModel
            home.forgetHost()
            tryCompare(home, "activeHostName", "Salon")
            verify(home.appModel !== launchModel)
            CompanionClient.launchReady("s", "Minecraft")
            verify(launchScreen.failed)
            compare(home.launchIndex, -1)
            compare(stackView.pushes, before)
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 2000)
            q1RestoreDjinger()
        }

        // LOG-05 : l'appairage du Companion se quitte par B ; l'accueil reprend la manette.
        function test_9y_q1CompanionPairingLeavesWithB() {
            var preference = home.preferredHost
            home.preferredHost = home.activeHostName
            CompanionClient.hostAddress = SystemStatus.hostAddress(ComputerManager, home.activeHostName)
            CompanionClient.certFingerprint = "q1b5"
            verify(screen.staged)
            keyClick(Qt.Key_Escape)                 // bouton B
            verify(!screen.staged)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
            CompanionClient.certFingerprint = ""
            CompanionClient.hostAddress = ""
            home.preferredHost = preference
        }

        // « Désappairer » sur le PC (401) : la saisie du code revient, même remise à plus tard par B,
        // et ne repart pas d'elle-même une fois refermée.
        function test_9y_q1RevokedTokenAsksForPairingOnce() {
            var preference = home.preferredHost, starts = CompanionClient.pairingStarts
            CompanionClient.paired = true
            home.companionPairingDismissed = "q1r1"          // remise à plus tard, autrefois
            home.preferredHost = home.activeHostName
            CompanionClient.hostAddress = SystemStatus.hostAddress(ComputerManager, home.activeHostName)
            CompanionClient.certFingerprint = "q1r1"
            verify(!screen.staged)
            CompanionClient.paired = false                   // le vrai client oublie son jeton…
            CompanionClient.pairingRevoked()                 // …puis le dit
            verify(screen.staged)
            compare(CompanionClient.pairingStarts, starts + 1)
            keyClick(Qt.Key_Escape)                          // B : plus tard
            verify(!screen.staged)
            wait(200)
            verify(!screen.staged)
            compare(CompanionClient.pairingStarts, starts + 1)
            CompanionClient.certFingerprint = ""
            CompanionClient.hostAddress = ""
            home.preferredHost = preference
            home.companionPairingDismissed = ""
        }

        // SEC-A-8 : un Companion d'un autre PC (ni l'adresse ni le nom du PC actif) n'ouvre
        // aucun écran de liaison et ne reçoit aucune demande de code.
        function test_9y_q1ForeignCompanionOpensNothing() {
            var starts = CompanionClient.pairingStarts
            CompanionClient.hostName = "Voisin"
            CompanionClient.hostAddress = "192.168.1.77"
            CompanionClient.certFingerprint = "cd34"
            verify(!screen.staged)
            compare(CompanionClient.pairingStarts, starts)
            keyClick(Qt.Key_Right)
            compare(screen.currentIndex, 1)
            CompanionClient.certFingerprint = ""
            CompanionClient.hostAddress = ""
            CompanionClient.hostName = "Djinger"
        }

        // LOG-08 : « Fermer et jouer » avec le Companion : le jeu en cours est fermé, puis le
        // lancement passe par POST /v1/launch → READY, comme un lancement normal.
        function test_9y_q1QuitAndLaunchGoesThroughTheCompanion() {
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            CompanionClient.launched = ""
            var apps = home.appModel, before = stackView.pushes, quits = apps.quits
            var companionQuits = CompanionClient.companionQuits
            apps.runningAppId = 101; apps.runningName = "Elden Ring"
            home.quitAndLaunch(home.currentTile().appIndex)     // Minecraft
            compare(CompanionClient.companionQuits, companionQuits + 1)   // le Companion ferme le jeu
            compare(apps.quits, quits)
            CompanionClient.gameQuitDone(true)                  // … puis Moonlight suit
            compare(apps.quits, quits + 1)
            compare(stackView.pushes, before)       // pas de lancement direct par QuitSegue
            compare(CompanionClient.launched, "")   // le jeu d'abord fermé
            apps.runningAppId = 0; apps.runningName = ""
            ComputerManager.quitAppCompleted(undefined)
            compare(CompanionClient.launched, "game-0")
            tryCompare(launchScreen, "active", true, 1000)
            verify(launchScreen.cancellable)
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 2000)
            compare(stackView.pushes, before)
        }

        // R5 : pendant une fermeture demandée depuis l'accueil, le jeu n'est plus proposé (une
        // seule demande au PC) ; un autre jeu choisi entre-temps part juste après.
        function test_9y_q1cQuitFromHomeOnceThenLaunch() {
            CompanionClient.paired = true; CompanionClient.eventsConnected = true
            CompanionClient.launched = ""
            var apps = home.appModel, companionQuits = CompanionClient.companionQuits
            apps.runningAppId = 101; apps.runningName = "Elden Ring"
            home.quitRunningGame()
            compare(CompanionClient.companionQuits, companionQuits + 1)
            compare(home.runningName(), "")             // ni Reprendre ni une seconde fermeture
            compare(home.runningId(), 0)
            home.launchApp(home.currentTile().appIndex)  // choisi pendant la fermeture
            compare(CompanionClient.launched, "")
            CompanionClient.gameQuitDone(true)
            apps.runningAppId = 0; apps.runningName = ""
            ComputerManager.quitAppCompleted(undefined)
            compare(CompanionClient.launched, "game-0")   // part une fois le PC libre
            tryCompare(launchScreen, "active", true, 1000)
            keyClick(Qt.Key_Escape)
            tryCompare(launchScreen, "active", false, 2000)
            home.closedGame = ""
        }

        // Profils : chacun ses favoris et son apparence ; « Qui joue ? » change de profil.
        function test_9ld2_profilesKeepTheirOwnFavorites() {
            profileReset()
            compare(home.profileList.length, 1)                       // « Joueur 1 », d'office
            var me = home.profileList[0].id
            var game = home.currentTile().name
            var before = home.favoriteNames().length
            home.toggleFavorite()
            compare(home.favoriteNames().length, before + 1)
            home.addProfile("Ami")
            compare(home.profileList.length, 2)
            compare(home.activeProfileInfo.name, "Ami")
            compare(home.favoriteNames().length, 0)                   // le nouveau profil part de zéro
            home.applySetting("accent", 2)                         // le bleu, pour l'ami
            tryVerify(function() { return Qt.colorEqual(Theme.accent, Theme.accentChoices[2]) })
            home.openWhoPlays()
            var d = findItem(function(c) { return c.activeId !== undefined && c.opened })
            verify(d)
            compare(d.profiles.length, 2)
            compare(d.count, 3)                                       // + la tuile « Ajouter »
            d.focusedIndex = 0
            d.activate()                                              // retour au premier
            compare(home.activeProfileInfo.id, me)
            tryVerify(function() { return Qt.colorEqual(Theme.accent, Theme.accentChoices[0]) })   // son accent
            verify(home.favoriteNames().indexOf(game) >= 0)           // ses favoris
            home.removeProfile(home.profileList[1].id)
            compare(home.profileList.length, 1)
            home.toggleFavorite()
            compare(home.favoriteNames().length, before)
        }

        // Première configuration : la clé SteamGridDB collée depuis le téléphone (code QR).
        function test_9lc_setupArtBankFromThePhone() {
            var calls = CompanionClient.artCalls.length
            home.openSetupArtBank()
            verify(PhoneUpload.url !== "")                   // la page web est ouverte, le code affiché
            PhoneUpload.textReceived("cle123")
            compare(CompanionClient.artCalls[calls], "key:cle123")
            CompanionClient.artProviderSet(true)
            compare(home.setupArtBank, 1)
            compare(PhoneUpload.url, "")                     // le code s'en va
            home.openSetupArtBank()
            PhoneUpload.textReceived("mauvaise")
            CompanionClient.artProviderSet(false)
            compare(home.setupArtBank, -1)
            home.setupArtBank = 0
        }

        // Le bouton de profil de l'accueil : dans la barre, avec le prénom, et il ouvre « Qui joue ? ».
        function test_9ld3_profileButtonOnHome() {
            var bar = findItem(function(c) { return c.profileShown !== undefined && c.keys !== undefined })
            verify(bar)
            verify(bar.keys.indexOf("profile") >= 0)
            compare(bar.profileName, home.activeProfileInfo.name)
            bar.activate("profile")
            var d = findItem(function(c) { return c.activeId !== undefined && c.opened })
            verify(d)
            compare(d.activeId, home.activeProfileInfo.id)
            d.close()
        }

        // Supprimer : un simple appui confirme ; le profil actuel part après le passage à un autre (avec
        // son code), et B pendant ce passage annule tout.
        function test_9ld6_deleteProfiles() {
            profileReset()
            var me = home.activeProfileInfo.id
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            home.addProfile("Zoé", "4321")                      // (passe sur Zoé)
            var zoe = home.activeProfileInfo.id
            home.openProfileMenu(me)                            // « Joueur 1 » : sans code
            profileMenuChoose("delete")
            var confirm = findItem(function(c) { return c.holdToConfirm !== undefined && c.opened && c.title === "Supprimer Joueur 1 ?" })
            verify(confirm)
            verify(!confirm.holdToConfirm)                      // un appui suffit
            home.pendingDelete = ""
            confirm.close()
            home.deleteProfile(zoe)                             // le profil actuel : on passe d'abord à l'autre
            compare(home.activeProfileInfo.id, me)              // (sans code)
            compare(home.profileList.length, 1)
            compare(home.profileList[0].id, me)
            home.addProfile("Zoé", "4321")
            zoe = home.activeProfileInfo.id
            home.switchProfile(me)
            home.deleteProfile(me)                              // vers Zoé : son code est demandé
            verify(pad.opened)
            keyClick(Qt.Key_Escape)                             // B : rien ne part
            compare(home.profileList.length, 2)
            compare(home.pendingDelete, "")
            home.removeProfile(zoe)
        }

        // « … est associé » : survolé à la souris, « Continuer » reste là (ses états remplaçaient ceux
        // du survol : il disparaissait).
        function test_9lc3_pairContinueSurvivesHover() {
            var setup = find(home.Window.window.contentItem, "firstStep")
            setup.pair.done = true
            var cta = null
            for (var i = 0; i < setup.pair.children.length; i++) {
                var c = setup.pair.children[i]
                if (c.held !== undefined && c.primary === true && c.glyph === "A") cta = c
            }
            verify(cta)
            tryCompare(cta, "opacity", 1, 3000)
            cta.hovered = true
            wait(400)
            compare(cta.opacity, 1)                           // (visible dépend aussi des parents, masqués ici)
            cta.hovered = false
            setup.pair.done = false
        }

        // Un code QR de clé : la ligne « même Wi-Fi », et Y pour la saisir à la manette à la place.
        function test_9ld8_typeTheKeyInstead() {
            var prompt = findItem(function(c) { return c.typeRequested !== undefined && c.typeable !== undefined })
            var keys = CompanionClient.steamKeys.length
            home.openSteamKeyPrompt()
            verify(prompt.opened && prompt.typeable)
            prompt.typeRequested()                              // Y
            verify(!prompt.opened)
            compare(PhoneUpload.url, "")                        // la page du téléphone est refermée
            compare(home.keyboardFor, "keySteam")
            var kb = findItem(function(c) { return c.minLength !== undefined && c.masked !== undefined })
            kb.close()                                          // (comme submit() : fermé, puis accepté)
            kb.accepted(" abcdef0123456789abcdef0123456789 ")
            compare(CompanionClient.steamKeys[keys], "abcdef0123456789abcdef0123456789")
            home.openProfilePhoto(home.activeProfileInfo.id)    // une photo : pas de saisie possible
            verify(prompt.opened && !prompt.typeable)
            prompt.cancelled()
        }

        // « + » de Qui joue ? : prénom et code, puis la suite de « Vous » (photo, compte Steam) dans le
        // parcours de la configuration ; un compte déjà pris se confirme ; le compte bascule à la fin.
        function test_9ld7_newProfileWalkthrough() {
            profileReset()
            var me = home.activeProfileInfo.id
            home.setProfileSteam(me, "765611980001", "Marco")
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            var setup = find(home.Window.window.contentItem, "firstStep")
            home.newProfileNamed("Zoé")
            for (var k = 0; k < 2; k++) { keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return) }
            verify(!pad.opened)
            compare(home.activeProfileInfo.name, "Zoé")
            verify(home.addingProfile && setup.shown)
            compare(setup.step, "profile")
            compare(setup.firstStep, "profile")
            home.profileAction("continue")                       // (son code est déjà là)
            compare(setup.step, "steam")
            tryVerify(function() { return home.setupSteam.state === "done" })
            compare(setup.steamRows[0].sub, "Déjà le compte de Joueur 1")
            var switches = CompanionClient.accountSwitches.length
            home.setupSteamAction("steam:765611980001")          // déjà pris : on confirme d'abord
            var confirm = findItem(function(c) { return c.holdToConfirm !== undefined && c.opened && c.title === "Marco est déjà le compte de Joueur 1" })
            verify(confirm)
            verify(!confirm.holdToConfirm)
            confirm.focusedButton = 1
            confirm.activate()
            compare(home.activeProfileInfo.steam, "765611980001")
            home.setupSteamAction("continue")                    // fini : le parcours se referme, le compte bascule
            verify(!home.addingProfile)
            tryVerify(function() { return !setup.shown })
            compare(CompanionClient.accountSwitches[switches], "765611980001")
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            var zoe = home.activeProfileInfo.id
            home.switchProfile(me)
            home.removeProfile(zoe)
            home.setProfileSteam(me, "", "")
        }

        // Le compte Steam d'un profil : choisi dans son menu, et le PC bascule quand on passe au profil.
        function test_9ld5_profileSteamAccount() {
            profileReset()
            var me = home.activeProfileInfo.id
            var switches = CompanionClient.accountSwitches.length
            home.openProfileMenu(me)
            profileMenuChoose("steam")
            var menu = null
            tryVerify(function() { menu = dialog("Compte Steam de " + home.activeProfileInfo.name); return menu !== null }, 2000)
            compare(menu.actions.map(function(a) { return a.key }), ["steam:765611980001", "steam:765611980002", "steamkey", "add", "none"])
            menu.focusedButton = 2                              // la clé d'API Steam, par le téléphone
            home.accountPickFor = me
            menu.activate()
            verify(PhoneUpload.url !== "")
            PhoneUpload.textReceived("ABCDEF0123456789ABCDEF0123456789")
            compare(CompanionClient.steamKeys[CompanionClient.steamKeys.length - 1], "ABCDEF0123456789ABCDEF0123456789")
            CompanionClient.steamApiKeySet(true, "")
            compare(PhoneUpload.url, "")                        // le code s'en va
            compare(home.phoneTextFor, "")
            home.openProfileMenu(me)
            profileMenuChoose("steam")
            tryVerify(function() { menu = dialog("Compte Steam de " + home.activeProfileInfo.name); return menu !== null }, 2000)
            menu.focusedButton = 1
            menu.activate()                                     // Léa : le profil actif, donc tout de suite
            compare(home.activeProfileInfo.steam, "765611980002")
            compare(home.activeProfileInfo.steamName, "Léa")
            compare(CompanionClient.accountSwitches[switches], "765611980002")
            verify(home.accountSwitching !== null)              // l'étagère attend
            CompanionClient.accountSwitch("steam", "765611980002", "SWITCHING", "")
            verify(home.accountSwitching !== null)
            CompanionClient.accountSwitch("steam", "765611980002", "DONE", "")
            compare(home.accountSwitching, null)
            // Refus du PC (jeu en cours) : l'attente s'arrête, la raison est dite.
            home.applyProfileAccount()
            CompanionClient.accountSwitch("steam", "765611980002", "ERROR", "GAME_RUNNING")
            compare(home.accountSwitching, null)
            compare(home.accountError("GAME_RUNNING"), "Fermez d'abord le jeu en cours sur le PC : Steam garde l'ancien compte.")
            home.accountPickFor = me                            // « Aucun » : plus de bascule
            home.accountMenuChosen("none")
            compare(home.activeProfileInfo.steam, "")
            home.applyProfileAccount()
            compare(home.accountSwitching, null)
        }

        // Profil A, puis B, puis A pendant la bascule vers B : à sa fin, le PC repasse au compte de A.
        function test_9ld5b_accountSwitchFollowsTheActiveProfile() {
            profileReset()
            var me = home.activeProfileInfo.id
            home.setProfileSteam(me, "765611980001", "Marco")
            home.addProfile("Léa")
            var lea = home.activeProfileInfo.id
            home.setProfileSteam(lea, "765611980002", "Léa")
            home.applyProfileAccount()
            CompanionClient.accountSwitch("steam", "765611980002", "DONE", "")
            compare(home.accountSwitching, null)
            var switches = CompanionClient.accountSwitches.length
            home.switchProfile(me)                              // A : bascule vers 0001
            home.switchProfile(lea)                             // B, avant la fin : rien de plus pour l'instant
            home.switchProfile(me)                              // A
            compare(CompanionClient.accountSwitches.length, switches + 1)
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            compare(home.accountSwitching, null)                // A, comme le PC : rien à rejouer
            home.switchProfile(lea)                             // B : bascule vers 0002…
            home.switchProfile(me)                              // …et A avant sa fin
            compare(CompanionClient.accountSwitches[CompanionClient.accountSwitches.length - 1], "765611980002")
            CompanionClient.accountSwitch("steam", "765611980002", "DONE", "")
            compare(CompanionClient.accountSwitches[CompanionClient.accountSwitches.length - 1], "765611980001")   // rejouée
            verify(home.accountSwitching !== null && home.accountSwitching.id === "765611980001")
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            compare(home.accountSwitching, null)
            compare(CompanionClient.accountSwitches.length, switches + 3)
            // Erreurs du PC : une seule tentative de plus, jamais en boucle.
            home.switchProfile(lea)                             // vers 0002…
            home.switchProfile(me)                              // …A pendant ce temps
            CompanionClient.accountSwitch("steam", "765611980002", "ERROR", "DOWNLOAD_IN_PROGRESS")
            compare(CompanionClient.accountSwitches.length, switches + 5)   // rejouée vers 0001
            home.switchProfile(lea)                             // B pendant la bascule rejouée
            CompanionClient.accountSwitch("steam", "765611980001", "ERROR", "DOWNLOAD_IN_PROGRESS")
            compare(home.accountSwitching, null)                // pas de nouvelle tentative
            compare(CompanionClient.accountSwitches.length, switches + 5)
            compare(home.accountError("DOWNLOAD_IN_PROGRESS"), "Un téléchargement Steam est en cours ou en pause : terminez-le ou annulez-le avant de changer de compte.")
            compare(home.accountError("STEAM_LOGIN"), "Steam n'a pas pu se connecter à ce compte : reconnectez-le (Ajouter un compte). Le compte précédent est revenu.")
            home.switchProfile(me)
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            compare(home.accountSwitching, null)
            profileReset()
        }

        // Prendre le compte Steam d'un autre profil : son code d'abord.
        function test_9ld8_anotherProfilesSteamAccountNeedsItsCode() {
            profileReset()
            var me = home.activeProfileInfo.id
            home.setProfileSteam(me, "765611980001", "Marco")
            home.setProfilePin(me, "1234")
            home.addProfile("Léa")
            var lea = home.activeProfileInfo.id
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            var take = function() {
                home.chooseSteamAccount(lea, "765611980001", "Marco", true)
                var confirm = findItem(function(c) { return c.holdToConfirm !== undefined && c.opened && c.title === "Marco est déjà le compte de Joueur 1" })
                verify(confirm)
                confirm.focusedButton = 1
                confirm.activate()
                verify(pad.opened)
            }
            take()
            keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_Return)
            verify(pad.opened)                                  // mauvais code : rien ne change
            verify(!home.activeProfileInfo.steam)
            keyClick(Qt.Key_Escape)
            verify(!pad.opened)
            verify(!home.activeProfileInfo.steam)
            take()
            keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return)
            verify(!pad.opened)
            compare(home.activeProfileInfo.steam, "765611980001")
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            home.switchProfile(me)
            CompanionClient.accountSwitch("steam", "765611980001", "DONE", "")
            compare(home.accountSwitching, null)
            profileReset()
        }

        // Le code d'un profil : après 5 erreurs, une attente (30 s, puis le double, 5 min au plus),
        // pendant laquelle même le bon code ne passe pas.
        function test_9ld9_profileCodeWaitsAfterFiveErrors() {
            profileReset()
            var me = home.activeProfileInfo.id
            home.addProfile("Léa", "1234")
            var lea = home.activeProfileInfo.id
            home.switchProfile(me)
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            var wrong = function() { keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_Return) }
            var right = function() { keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return) }
            home.requestProfile(lea)
            verify(pad.opened)
            for (var k = 0; k < 4; k++) wrong()
            compare(pad.waitSeconds, 0)
            wrong()                                             // 5e : 30 s
            verify(pad.opened)
            compare(pad.waitSeconds, 30)
            right()                                             // pendant l'attente : refusé
            compare(home.activeProfileInfo.id, me)
            verify(pad.opened)
            home.pinLockedUntil = Date.now() - 1                // l'attente est passée
            compare(pad.waitSeconds, 0)
            wrong()                                             // 6e : le double
            compare(pad.waitSeconds, 60)
            home.pinLockedUntil = 0
            home.pinFailures = 9
            wrong()                                             // 10e : 5 min au plus
            compare(pad.waitSeconds, 300)
            home.pinLockedUntil = 0
            right()
            compare(home.activeProfileInfo.id, lea)
            compare(home.pinFailures, 0)                        // le bon code remet le compte à zéro
            profileReset()
        }

        // Code oublié : le code que le PC affiche (liaison du Companion refaite) en fait choisir un
        // nouveau, puis ce qui attendait le code reprend. PC absent : c'est dit, rien ne change.
        function test_9lda_forgottenProfileCodeIsReplacedFromThePc() {
            profileReset()
            var me = home.activeProfileInfo.id
            home.addProfile("Léa", "1234")
            var lea = home.activeProfileInfo.id, old = home.activeProfileInfo.pin
            home.switchProfile(me)
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            var link = findItem(function(c) { return c.submitted !== undefined && c.opened !== undefined && c.codeFocus !== undefined })
            var starts = CompanionClient.pairingStarts
            home.requestProfile(lea)
            verify(pad.forgettable)
            keyClick(Qt.Key_Hangup)                             // Y, console jamais liée au Companion
            verify(pad.opened && !link.opened)
            verify(pad.notice.indexOf("HostCompanion") >= 0)
            CompanionClient.paired = true
            keyClick(Qt.Key_Hangup)                             // lié, mais éteint
            verify(pad.opened && !link.opened)
            verify(pad.notice.indexOf("Djinger ne répond pas") === 0)
            compare(CompanionClient.pairingStarts, starts)
            compare(home.profileById(lea).pin, old)

            CompanionClient.eventsConnected = true
            keyClick(Qt.Key_Hangup)
            verify(link.opened && !pad.opened)
            verify(link.activeFocus)
            verify(home.homeBlocked)
            compare(CompanionClient.pairingStarts, starts + 1)
            for (var d = 1; d <= 6; d++) keyClick(Qt.Key_0 + d)
            keyClick(Qt.Key_Return)
            compare(CompanionClient.confirmedCode, "123456")
            CompanionClient.pairingFailed("PAIR_CODE_INVALID", 0)
            verify(link.opened && link.error && !link.busy)     // on réessaie
            keyClick(Qt.Key_Return)
            CompanionClient.pairingSucceeded()
            verify(!link.opened)
            verify(pad.opened && !pad.forgettable)              // un nouveau code, deux fois
            compare(home.profileById(lea).pin, old)
            compare(home.activeProfileInfo.id, me)
            for (var k = 0; k < 2; k++) {
                keyClick(Qt.Key_5); keyClick(Qt.Key_6); keyClick(Qt.Key_7); keyClick(Qt.Key_8); keyClick(Qt.Key_Return)
            }
            verify(!pad.opened)
            compare(home.activeProfileInfo.id, lea)
            verify(home.activeProfileInfo.pin !== old && home.activeProfileInfo.pin !== "")
            profileReset()
        }

        // Abandon ou échec : l'ancien code et l'attente après 5 erreurs restent ; « Code oublié »
        // s'ouvre pendant cette attente. Une liaison qui aboutit après l'abandon n'ouvre rien.
        function test_9ldb_forgottenCodeFailureKeepsCodeAndWait() {
            profileReset()
            var me = home.activeProfileInfo.id
            home.addProfile("Léa", "1234")
            var lea = home.activeProfileInfo.id, old = home.activeProfileInfo.pin
            home.switchProfile(me)
            CompanionClient.paired = CompanionClient.eventsConnected = true
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            var link = findItem(function(c) { return c.submitted !== undefined && c.opened !== undefined && c.codeFocus !== undefined })
            home.requestProfile(lea)
            for (var k = 0; k < 5; k++) {
                keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_Return)
            }
            compare(pad.waitSeconds, 30)
            var fails = [ function() { keyClick(Qt.Key_Escape) },                                   // B
                          function() { CompanionClient.pairingFailed("PAIR_EXPIRED", 0) },
                          function() { CompanionClient.pairingFailed("PAIR_RATE_LIMITED", 300) },
                          function() { CompanionClient.pairingFailed("PAIR_FAILED", 0) },
                          function() { CompanionClient.errorOccurred("pair/start: délai dépassé") } ]
            for (var f = 0; f < fails.length; f++) {
                keyClick(Qt.Key_Hangup)
                verify(link.opened, "essai " + f)
                fails[f]()
                verify(!link.opened && pad.opened && pad.activeFocus, "essai " + f)
                compare(pad.notice !== "", f > 0)
                verify(pad.waitSeconds > 20)
                compare(home.pinFailures, 5)
            }
            CompanionClient.pairingSucceeded()                  // trop tard
            verify(pad.forgettable)
            compare(home.profileById(lea).pin, old)
            home.pinLockedUntil = 0
            keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return)
            compare(home.activeProfileInfo.id, lea)
            home.choosePin("Léa", function() {})                // choisir un code : pas de « Code oublié »
            verify(!pad.forgettable)
            keyClick(Qt.Key_Hangup)
            verify(pad.opened && !link.opened)
            keyClick(Qt.Key_Escape)
            verify(!pad.opened)
            profileReset()
        }

        function test_9lc2_profileNameAndPhoto() {
            var id = home.activeProfileInfo.id
            home.profileAction("name")
            compare(home.keyboardFor, "profileRename")
            home.renameProfile(id, "  Léa ")
            compare(home.activeProfileInfo.name, "Léa")
            home.profileAction("photo")                      // le code QR s'ouvre
            verify(PhoneUpload.url !== "")
            PhoneUpload.imageReceived("/tmp/x.jpg")          // (la doublure rend le chemin tel quel)
            compare(home.activeProfileInfo.photo, "/tmp/x.jpg")
            compare(home.photoFor, "")
            PhoneUpload.stop()
            home.openProfileMenu(id)                         // et depuis Réglages › Profils (le sien : sans code)
            profileMenuChoose("rename")
            compare(home.keyboardFor, "profileRename")
            compare(home.renameFor, id)
            profileMenuChoose("photo")
            compare(home.photoFor, id)
            PhoneUpload.stop()
            home.photoFor = ""
        }

        // Le code à 4 chiffres : choisi à la création, demandé pour passer au profil, et pour ouvrir
        // le menu de celui de quelqu'un d'autre.
        function test_9ld4_profilePin() {
            profileReset()
            var me = home.activeProfileInfo.id
            var pad = findItem(function(c) { return c.digits !== undefined && c.entered !== undefined })
            home.newProfileNamed("Léa")
            verify(pad.opened)
            keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return)
            keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_9); keyClick(Qt.Key_Return)
            verify(pad.opened)                                // confirmation différente : on recommence
            keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return)
            verify(!pad.opened)
            compare(home.activeProfileInfo.name, "Léa")
            var lea = home.activeProfileInfo.id
            home.requestProfile(me)                           // « Joueur 1 » n'a pas de code : tout de suite
            compare(home.activeProfileInfo.id, me)
            home.requestProfile(lea)
            verify(pad.opened)
            keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_0); keyClick(Qt.Key_Return)
            verify(pad.opened)                                // mauvais code : on réessaie
            compare(home.activeProfileInfo.id, me)
            keyClick(Qt.Key_Escape)                           // B : abandon
            verify(!pad.opened)
            compare(home.activeProfileInfo.id, me)
            home.openProfileMenu(lea)                         // son menu : son code d'abord
            verify(pad.opened)
            keyClick(Qt.Key_1); keyClick(Qt.Key_2); keyClick(Qt.Key_3); keyClick(Qt.Key_4); keyClick(Qt.Key_Return)
            verify(!pad.opened)
            var menu = dialog("Léa")
            verify(menu)
            compare(menu.actions.map(function(a) { return a.key }), ["switch", "rename", "photo", "pin", "steam", "delete"])
            menu.close()
            home.startAddProfile()                            // un 3e profil : « Joueur 1 » choisit d'abord son code
            verify(pad.opened)
            keyClick(Qt.Key_Escape)
            home.removeProfile(lea)
            compare(home.profileList.length, 1)
        }

        // LOG-01 : l'AppModel et la session reçoivent l'identité du PC et de l'app, pas leur rang.
        function test_9y_q1bAppModelFollowsTheHostIdentity() {
            var pc = home.computerModel
            pc.append({ uuid: "uuid-Bureau", name: "Bureau", online: true, paired: true, statusUnknown: false, wakeable: true })
            pc.setProperty(0, "online", false)          // Djinger hors ligne : Bureau choisi
            home.pickActiveComputer()
            compare(home.activeHostName, "Bureau")
            compare(home.appModel.computerUuid, "uuid-Bureau")
            pc.setProperty(0, "online", true)
            q1RestoreDjinger()
            compare(home.appModel.computerUuid, "uuid-Djinger")
        }

        // Apollo réinstallé : le PC choisi revient en ligne sous une autre identité, à réappairer ;
        // l'ancienne reste hors ligne. C'est le PC en ligne qui compte, pas l'ancien « éteint ».
        function test_9y_apolloReinstalleEstReappaire() {
            var pc = home.computerModel, preference = home.preferredHost
            home.preferredHost = "Djinger"
            pc.append({ uuid: "uuid-neuf", name: "Djinger", online: true, paired: false, statusUnknown: false, wakeable: true })
            home.pickActiveComputer()
            compare(home.activeComputerIndex, 0)        // les deux répondent : l'appairé
            pc.setProperty(0, "online", false)
            tryCompare(home, "activeComputerIndex", 1)
            verify(home.activeHostOnline && !home.activeHostPaired && home.pairingNeeded())
            pc.setProperty(1, "online", false)          // PC éteint : l'appairé, à réveiller
            tryCompare(home, "activeComputerIndex", 0)
            home.preferredHost = preference
            pc.setProperty(0, "online", true)
            q1RestoreDjinger()
        }

        function test_9y_pinMoonlightManuelApresRefusDuCompanion() {
            CompanionClient.paired = true
            home.computerModel.setProperty(0, "paired", false)
            tryCompare(home, "pairingInFlight", true, 5000)
            var pin = home.pairingPin
            var panel = Array.from(screen.stage.children).find(function(item) { return item.code === pin })
            verify(panel !== undefined && pin !== "")
            try {
                verify(!panel.shown)
                CompanionClient.moonlightPinFailed("autre")
                verify(!panel.shown)
                CompanionClient.moonlightPinFailed(pin)
                verify(panel.shown)
                compare(panel.code, pin)
            } finally {
                home.computerModel.setProperty(0, "paired", true)
                home.handlePairingCompleted(null)
                CompanionClient.paired = false
            }
            verify(!panel.shown)
        }

        function test_9y_fermerEtJouerSansCompanion() {
            var apps = home.appModel, before = stackView.pushes, quits = apps.quits
            apps.runningAppId = 101; apps.runningName = "Elden Ring"
            var index = home.currentTile().appIndex
            home.quitAndLaunch(index)
            compare(stackView.pushes, before)
            compare(apps.quits, quits + 1)
            home.quitAndLaunch(index)   // une seule fermeture en vol
            compare(apps.quits, quits + 1)
            apps.runningAppId = 0; apps.runningName = ""
            ComputerManager.quitAppCompleted(undefined)
            tryCompare(stackView, "pushes", before + 1, 3000)
            apps.lastSession.connectionStarted()
            compare(curtain.title, "Minecraft")
            apps.lastSession.sessionFinished(0)
            home.returnedHome()
        }

        function test_9y_liaisonDemandeLePcChoisiEtSonAdresse() {
            var preference = home.preferredHost, starts = CompanionClient.pairingStarts
            var address = SystemStatus.hostAddress(ComputerManager, home.activeHostName)
            home.preferredHost = ""
            CompanionClient.hostAddress = address
            CompanionClient.certFingerprint = "test-choix"
            try {
                compare(CompanionClient.pairingStarts, starts)     // découverte seule
                CompanionClient.hostAddress = "192.0.2.10"       // autre PC du même nom
                home.openHostPicker()
                home.chooseHost(0)                               // choix explicite, même index
                compare(home.preferredHost, home.activeHostName)
                compare(CompanionClient.pairingStarts, starts)
                CompanionClient.hostAddress = address
                compare(CompanionClient.pairingStarts, starts + 1)
            } finally {
                CompanionClient.certFingerprint = ""
                CompanionClient.hostAddress = ""
                home.preferredHost = preference
            }
        }
    }
}
