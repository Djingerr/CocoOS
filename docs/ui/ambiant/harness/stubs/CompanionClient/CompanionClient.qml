pragma Singleton
import QtQuick
import "../.." as Harness

// Faux CompanionClient. La bibliothèque de démo est toujours disponible ; par
// défaut la console n'est pas appairée au Companion (ConsoleHome prend alors son
// chemin de lancement direct). Passer `paired` et `eventsConnected` à vrai pour
// le chemin Companion, puis émettre ses signaux à la main. Mêmes propriétés,
// méthodes et signaux que le vrai, pour ce qu'en fait ConsoleHome.
QtObject {
    id: stub
    property bool paired: false
    property double hostFreeBytes: -1
    property int storageRequests: 0
    function refreshStorage() { storageRequests++; hostFreeBytes = 871878361088 }   // 812 Go
    property bool eventsConnected: false
    property string certFingerprint: ""
    property string hostName: "Djinger"
    property string hostAddress: ""
    property var demo: Harness.DemoGames {}
    // MicController : absent des tests sauf s'ils l'allument (supported).
    property QtObject mic: QtObject {
        property bool supported: false
        property bool available: supported
        property bool sending: true
        property bool muted: false
        property real gain: 0.7
        property real levelDb: -14
        property real peakDb: -11
        property int levelState: 2
        property bool monitoring: false
        property bool headset: false
        property int source: 0
        property int hostReceiving: 1
        property bool badge: true
        property bool voiceAlert: true
        property bool introShown: false
        property int monitorContext: 0
        property bool observed: false
        signal changed()
        function setMonitoring(on) {
            if (on && (monitorContext === 0 || muted)) return false
            monitoring = on
            changed()
            return on
        }
        function setMonitorContext(context) {
            monitorContext = context
            if (context === 0) monitoring = false
        }
        function setObserved(on) { observed = on }
        function toggleMuted() { muted = !muted; changed() }
    }
    // Trace des appels, pour les tests
    property string launched: ""
    property int cancels: 0
    property int companionQuits: 0      // POST /v1/quit demandés (la réponse : gameQuitDone, à la main)
    property string probedAddress: ""   // connectToHost : repli quand mDNS ne trouve rien
    property int forgets: 0
    property string confirmedCode: ""
    property var updateAnswers: []
    property int libraryRefreshes: 0   // refreshLibrary() appelé (relevé de secours)
    property var downloadCalls: []      // « download:<id> », « pause:<id> », « cancel:<id> »
    // Jeux du PC hors démo (non installés…) : { id, name, isInstalled, downloadable, cover }
    property var extraGames: []
    property var uninstallCalls: []     // gameId de chaque désinstallation demandée
    property var artCalls: []           // « <id>:<cover>:<background> » de chaque choix d'image
    property string language: "fr"      // langue des fiches demandée au PC
    property string artPreview: ""      // l'URL rendue pour tout aperçu (vide : indisponible)
    // Fiche de démo (GamePage) : champs de GameInfo en plus, par gameId (Elden Ring).
    property var details: ({
        "game-1": {
            isInstalled: true, uninstallable: true,
            coverChoices: ["C:\\pn\\elden.jpg", "https://cdn/elden-600x900.jpg"],
            backgroundChoices: ["C:\\steam\\library_hero.jpg", "https://cdn/ss1.jpg", "https://cdn/ss2.jpg"],
            coverChoice: 0, backgroundChoice: 0,
            genres: ["Action", "RPG", "Monde ouvert"], releaseDate: "2022-02-25T00:00:00",
            developers: ["FromSoftware"], publishers: ["Bandai Namco", "FromSoftware"],
            ageRatings: ["ESRB M", "PEGI 16"], installSizeBytes: 53365000000,
            description: "<p>Lève-toi, Sans-éclat, et laisse-toi guider par la grâce pour brandir la puissance du Cercle d&apos;Elden.</p>"
                + "<h2>Un vaste monde</h2><ul><li>Des plaines immenses</li><li>Des donjons labyrinthiques</li></ul>"
                + new Array(12).join("<p>Un monde ouvert foisonnant, où chaque région cache ses secrets, ses ennemis redoutables et ses trésors oubliés.</p>")
        }
    })
    // Images de fond et logos « en cache », par gameId (file://…)
    property var backgrounds: ({})
    property var logos: ({})

    signal libraryChanged()
    signal pairingFailed(string code, int retryAfterSec)
    signal pairingSucceeded()
    signal errorOccurred(string message)
    signal pairingRevoked()             // 401 : le vrai oublie son jeton (paired faux) avant de l'émettre
    signal moonlightPinFailed(string pin)
    signal launchStateChanged(string sessionId, string gameId, string state)
    signal updateRequired(string sessionId, string gameId, double sizeBytes)
    signal updateProgress(string sessionId, double pct, double bytesDone, double bytesTotal, int retryInSec)
    signal launchReady(string sessionId, string apolloAppId)
    signal launchFailed(string sessionId, string code, string message)
    signal downloadStateChanged(string gameId, string state, double bytesDone, double bytesTotal, string error)
    signal downloadFailed(string gameId, string code, var details)
    signal uninstallStateChanged(string gameId, string state)
    signal uninstallFailed(string gameId, string code)
    signal artChoiceReady(string gameId, string kind, int index, string url)
    signal artChosen(string gameId, bool ok)
    signal gameQuitDone(bool closed)

    function startDiscovery() {}
    function connectToHost(address) { probedAddress = address }
    function games() {
        var list = []
        for (var i = 0; i < demo.count; i++) {
            var g = demo.get(i)
            list.push(Object.assign({ id: "game-" + i, name: g.name, source: g.source,
                                      lastPlayed: g.lastPlayed, playtimeSeconds: g.playtimeSeconds,
                                      background: backgrounds["game-" + i] || "",
                                      logo: logos["game-" + i] || "" }, details["game-" + i] || {}))
        }
        // Un jeu de `extraGames` remplace son homonyme de démo (le vrai host n'a qu'une entrée par jeu).
        var replaced = extraGames.filter(function(g) { return !g.homonym }).map(function(g) { return g.name })
        return list.filter(function(g) { return replaced.indexOf(g.name) < 0 }).concat(extraGames)
    }
    function gameIdForName(name) {
        var found = games().filter(function(g) { return g.name.toLowerCase() === name.toLowerCase() })
        return found.length === 1 ? found[0].id : ""
    }
    property int pairingStarts: 0       // POST /v1/pair/start demandés
    function startPairing(deviceName) { pairingStarts++; pairingName = deviceName }
    function confirmPairing(code) { confirmedCode = code }
    signal hostForgotten()
    function forgetHost() { forgets++ }
    property string consoleName: ""
    property string pairingName: ""     // le nom donné au PC à l'association
    function submitMoonlightPin(pin) {}
    function launch(gameId) { launched = gameId }
    function respondUpdate(accept) { updateAnswers = updateAnswers.concat([accept]) }
    function cancelLaunch() { cancels++ }
    property var phantomCancels: []     // « <sessionId>:<gameId> » de chaque cancelAndLaunch
    function cancelAndLaunch(sessionId, gameId) { phantomCancels = phantomCancels.concat([sessionId + ":" + gameId]); launched = gameId }
    function quitGame() { companionQuits++ }
    property bool streamActive: false
    function setStreamActive(active) { streamActive = active }
    function refreshLibrary() { libraryRefreshes++ }
    property int resyncs: 0            // resync() : liaisons rouvertes (réveil, flux perdu)
    function resync() { resyncs++; libraryRefreshes++ }
    function download(gameId) { downloadCalls = downloadCalls.concat(["download:" + gameId]) }
    function pauseDownload(gameId) { downloadCalls = downloadCalls.concat(["pause:" + gameId]) }
    function cancelDownload(gameId) { downloadCalls = downloadCalls.concat(["cancel:" + gameId]) }
    function uninstall(gameId) { uninstallCalls = uninstallCalls.concat([gameId]) }
    function fetchArtChoice(gameId, kind, index) { artChoiceReady(gameId, kind, index, artPreview) }
    function uploadArt(gameId, kind, path) { artCalls = artCalls.concat([gameId + ":" + kind + ":" + path]) }
    signal artRemoved(string gameId, int index, bool ok)
    signal speedTestDone(real mbps)
    signal libraries(var list, bool ok)
    signal accounts(var steam, bool ok)
    signal accountSwitch(string store, string id, string state, string error)
    signal accountAdd(bool ok)
    property var steamAccounts: ({ current: "765611980001", accounts: [ { id: "765611980001", name: "Marco" },
                                                                        { id: "765611980002", name: "Léa" } ] })
    property var accountSwitches: []
    property int accountAdds: 0
    signal steamApiKeySet(bool ok, string code)
    property var steamKeys: []
    function setSteamApiKey(key) { steamKeys = steamKeys.concat([key]) }
    function fetchAccounts() { Qt.callLater(function() { stub.accounts(stub.steamAccounts, true) }) }
    function switchAccount(store, id) { accountSwitches = accountSwitches.concat([id]) }
    function addAccount(store) { accountAdds++ }
    signal libraryConnect(string pluginId, bool ok)
    property int speedTests: 0
    property var libraryConnects: []
    function speedTest() { speedTests++ }
    property int libraryFetches: 0
    function fetchLibraries() { libraryFetches++ }
    property var hostUpdate: ({})       // mise à jour de HostCompanion sur le PC (/v1/update)
    property int hostUpdates: 0
    property string hostVersion: ""
    property string tooOld: ""          // "host" ou "console" : versions incompatibles
    property int reports: 0
    signal reportReady(string path)
    function fetchReport() { reports++ }
    signal hostUpdateRefused(string code)
    function installHostUpdate() { hostUpdates++ }
    property var reconnect: []          // magasins à reconnecter sur le PC (/v1/library)
    property int renewals: 0            // renewIdentity() : nouvelle identité Moonlight
    function renewIdentity() { renewals++ }
    function connectLibrary(pluginId) { libraryConnects = libraryConnects.concat([pluginId]) }
    function removeArt(gameId, kind, index) { artCalls = artCalls.concat(["remove:" + gameId + ":" + kind + ":" + index]) }
    signal artProvider(bool configured)
    signal artProviderSet(bool ok)
    function fetchArtProvider() {}
    function setArtProviderKey(key) { artCalls = artCalls.concat(["key:" + key]) }
    function chooseArt(gameId, cover, background) { artCalls = artCalls.concat([gameId + ":" + cover + ":" + background]) }
}
