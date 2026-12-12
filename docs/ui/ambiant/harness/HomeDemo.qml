import QtQuick
import "../../../../app/gui/console"
import "../../../../app/gui/console/Format.js" as Format
import "../../../../app/gui/console/StreamProfiles.js" as Profiles

// L'écran d'accueil « Ambiant » (HomeScreen) alimenté par les jeux de démo, sans
// ConsoleHome ni backend Moonlight. Flèches gauche/droite pour changer de jeu
// (maintenir pour la répétition), Y pour les options, Entrée pour lancer : la
// séquence de lancement suit alors le minutage de la maquette, puis revient.
//
// Arguments du harnais :
//   focus  index du jeu sélectionné au départ (0 à 9)
//   goto   index vers lequel se déplacer à `at` ms (pour capturer une transition)
//   do     actions jouées à `at` ms, séparées par des virgules et espacées de
//          150 ms : options, up, down, left, right, a, launch, cancel (B pendant le lancement),
//          tab (onglet suivant),
//          hold / release (A enfoncé / relâché, sans agir : étagère et bouton Jouer, ou panneau ouvert),
//          partie en cours (running=…) : hero (haut : les boutons du héros), heroright (Quitter),
//          holdquit / releasequit (A tenu / lâché sur Quitter),
//          île de notification : pad (une manette arrive), lost / back (PC perdu / retrouvé),
//          lowbattery (batterie sous le seuil), b (B la referme),
//          icônes de droite : sys (haut : la barre haute a la manette), sysleft / sysright, sysa (A)
//   at     instant de `goto` / `do`, en ms (300 par défaut)
//   drift  0 pour figer la dérive du fond (captures comparables aux références)
//   sound  0 pour couper les sons (coupés d'office pendant une capture)
//   connected=0, signal=0..4, battery=0..100, charging=1   états de la barre haute
//   network=good|fair|poor   réseau vu par les profils de flux (Options > Flux > Profil)
//   advanced=1               réglages avancés allumés au départ
//   running=N                le jeu N tourne sur le PC : Reprendre la partie, Quitter la partie
//   pad=xbox|playstation|nintendo, padbattery=0..3          manette (glyphes, batterie)
// Pour comparer à une référence, capturer après l'entrée de l'écran : delay=2500.
HomeScreen {
    id: demo

    property var args: ({})
    readonly property var game: games.count > 0 ? games.get(currentIndex) : null
    // Réglages de la maquette (tableau SETTINGS du prototype)
    property var settings: ({ streamProfile: 1, advanced: args.advanced === "1" ? 1 : 0, res: 1, fps: 1, rateAuto: 1, rate: 20,
                              codec: 0, hdr: 0, sounds: 1 })
    // Profil de flux, sur l'écran du harnais (1280 × 800, 60 Hz) ; Manuel : les réglages ci-dessous.
    readonly property var chosen: Profiles.launchSettings(Profiles.KEYS[settings.streamProfile], {
        width: 1280, height: 800, refresh: 60, quality: args.network || "good",
        defaultKbps: function(w, h, fps) { return Math.round(w * h * fps / 6220.8 / 1000) * 1000 } })
    readonly property var profileRow: ({
        key: "streamProfile", label: "Profil", segments: true, index: settings.streamProfile,
        options: ["Compétitif", "Équilibré", "Qualité", "Économie", "Manuel"],
        hiddenOptions: settings.advanced === 1 || settings.streamProfile === 4 ? [] : [4],
        note: chosen && settings.streamProfile !== 3 && args.network === "fair" ? "Réseau moyen : un cran plus bas"
            : chosen && settings.streamProfile !== 3 && args.network === "poor" ? "Réseau faible : deux crans plus bas" : "",
        stats: [ { label: "Définition", value: (chosen ? chosen.height : 800) + "p" },
                 { label: "Images/s", value: "" + (chosen ? chosen.fps : [30, 60, 90, 120][settings.fps]) },
                 { label: "Débit", value: Math.round(chosen ? chosen.bitrateKbps / 1000 : settings.rate) + " Mb/s" },
                 { label: "Priorité", value: ["latence", "équilibre", "image", "≈ 2,3 Go/h", "vos réglages"][settings.streamProfile] } ],
        description: ["Le plus réactif : toutes les images de l'écran, pour les jeux rapides.",
                      "Le meilleur compromis entre image et fluidité, adapté à votre réseau.",
                      "La plus belle image, quand le réseau suit.",
                      "Moins de données et de batterie : environ 2,3 Go par heure.",
                      "Vos propres réglages, dans les réglages avancés."][settings.streamProfile] })

    focus: true
    model: DemoGames { id: games }
    ready: games.count > 0
    currentIndex: Number(args.focus || 0)
    driftAllowed: args.drift !== "0"

    title: game ? game.name : ""
    source: game ? Format.sourceName(game.source) : ""
    lastPlayed: game ? Format.lastPlayed(game.lastPlayed, new Date()) : ""
    playtime: game ? Format.playtime(game.playtimeSeconds) : ""
    updateNote: game ? game.updateNote : ""
    backdrop: game ? game.boxart : ""
    property int runningIndex: args.running !== undefined ? Number(args.running) : -1
    running: currentIndex === runningIndex
    runningGame: runningIndex >= 0 && runningIndex < games.count ? games.get(runningIndex).name : ""
    onQuitRequested: quitDone.start()               // le PC met un moment à fermer le jeu
    Timer { id: quitDone; interval: 1200; onTriggered: demo.runningIndex = -1 }

    hostName: "Djinger"
    connected: args.connected !== "0"
    companionMissing: args.companion === "0"   // île « Informations du PC indisponibles » (après Theme.companionWait)
    latencyMs: 9
    signalStrength: Number(args.signal || 4)
    batteryPercent: Number(args.battery || 82)
    charging: args.charging === "1"
    batteryDetails: charging ? { minutes: 48, watts: 18.2, status: "Charging" }
                             : { minutes: 194, watts: 6.8, status: "Discharging" }
    wifi: ({ ssid: "Maison-5G", strength: 86, secured: true })
    wifiChangeable: true
    onSystemRequested: function(key) { console.info("[demo] " + key) }
    controllerBattery: args.padbattery !== undefined ? Number(args.padbattery) : -1
    timeText: "21:30"

    optionsSubtitle: "Djinger · connecté · 4 ms"
    optionTabs: [
        { label: "Flux", rows: [
            profileRow,
            { key: "advanced", label: "Réglages avancés", options: ["Désactivé", "Activé"], index: settings.advanced,
              toggle: true, revealsAdvanced: true },
            { key: "res", label: "Résolution", options: ["720p", "Natif 1280×800", "1080p"], index: settings.res,
              auto: chosen !== null, advanced: true },
            { key: "fps", label: "Images par seconde", options: ["30", "60", "90", "120"], index: settings.fps,
              auto: chosen !== null, advanced: true },
            { key: "rateAuto", label: "Débit automatique", options: ["Désactivé", "Activé"], index: settings.rateAuto,
              toggle: true, advanced: true, hidden: chosen !== null },
            { key: "rate", label: "Débit", slider: true, value: chosen ? Math.round(chosen.bitrateKbps / 1000) : settings.rate,
              auto: chosen !== null || settings.rateAuto === 1, min: 5, max: 150, stops: [10, 20, 40, 80], format: "%1 Mb/s",
              advanced: true },
            { key: "codec", label: "Codec", options: ["Auto (AV1)", "H.264", "HEVC", "AV1"], index: settings.codec, advanced: true },
            { key: "hdr", label: "HDR", options: ["Désactivé", "Activé"], index: settings.hdr, toggle: true, advanced: true }
        ] },
        { label: "Console", rows: [
            { key: "brightness", label: "Luminosité", options: ["40 %", "50 %", "60 %", "70 %"], index: 2 },
            { key: "volume", label: "Volume", options: ["60 %", "70 %", "80 %"], index: 1 },
            { key: "sleep", label: "Mise en veille après", options: ["1 min", "2 min", "5 min"], index: 1 },
            { key: "buttons", label: "Boutons", options: ["Auto", "Xbox", "PlayStation", "Nintendo"], index: 0 },
            { key: "sounds", label: "Sons", options: ["Coupés", "Activés"], index: settings.sounds, toggle: true },
            { key: "wifi", label: "Wi-Fi", value: "Maison-5G", action: true }
        ] }
    ]
    onOptionChanged: function(key, index) {
        var next = Object.assign({}, settings)
        next[key] = index
        if (key === "rate") next.rateAuto = 0          // le curseur repasse en débit fixe
        if (key === "advanced" && index === 0 && next.streamProfile === 4) next.streamProfile = 1   // plus de Manuel
        settings = next
    }
    onForgetRequested: console.info("[demo] oublier Djinger")
    onLaunchRequested: launch()

    Component.onCompleted: {
        Sounds.enabled = args.out === undefined && args.sound !== "0"
        Theme.buttonLayout = args.pad || "xbox"
    }
    Keys.onHangupPressed: options.open()
    Keys.onPressed: function(event) { if (event.key === Qt.Key_Y) options.open() }

    // --- Lancement, au minutage de la maquette : une étape toutes les 680 ms ---
    function launch() {
        if (pressed) return
        Sounds.play("select")
        pressed = true
        launchOpen.start()
    }
    Timer {
        id: launchOpen
        interval: Theme.launchPress
        onTriggered: {
            demo.launching = true
            launchScreen.step = 0
            launchScreen.steps = ["Réveil de Djinger"]
                .concat(demo.game.updateNote ? ["Mise à jour de 2,4 Go sur le PC"] : [])
                .concat(["Lancement de " + demo.game.name, "Ouverture du flux 800p60 AV1"])
            launchScreen.image = demo.game.boxart
            launchScreen.origin = demo.activeThumbRect          // il part de la vignette
            launchScreen.thumbnail = demo.game.boxart
            launchScreen.open()
        }
    }
    Timer {
        interval: 680               // étape de démo (l'ancien jeton Theme.launchStep a été retiré)
        repeat: true
        running: launchScreen.active && launchScreen.loaderShown
        onTriggered: {
            if (launchScreen.step < launchScreen.steps.length - 1) {
                launchScreen.step++
            } else {
                // Ici le vrai flux démarrerait ; la démo revient à l'accueil.
                Sounds.play("ready")
                launchScreen.close(true)
                demo.launching = false
                demo.pressed = false
                demo.shelf.forceActiveFocus()
            }
        }
    }
    LaunchScreen {
        id: launchScreen
        anchors.fill: parent
        cancellable: true
        onCancelRequested: {
            Sounds.play("back")
            close(true)
            demo.launching = false
            demo.pressed = false
            demo.shelf.forceActiveFocus()
        }
    }

    // --- Actions scriptées (captures) ---
    property var script: (args["do"] || "").split(",").filter(function(a) { return a !== "" })
    Timer {
        interval: Number(demo.args.at || 300)
        running: demo.args.goto !== undefined || demo.script.length > 0
        onTriggered: {
            if (demo.args.goto !== undefined)
                demo.currentIndex = Number(demo.args.goto)
            scriptStep.start()
        }
    }
    Timer {
        id: scriptStep
        interval: 150
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            if (demo.script.length === 0) { stop(); return }
            var action = demo.script.shift()
            if (action === "options") demo.options.open()
            else if (action === "up") demo.options.step(-1)
            else if (action === "down") demo.options.step(1)
            else if (action === "left") demo.options.change(-1, false)
            else if (action === "right") demo.options.change(1, false)
            else if (action === "a") demo.options.activate()
            else if (action === "launch") demo.launch()
            else if (action === "cancel") launchScreen.cancelRequested()
            else if (action === "tab") demo.options.switchTab(1)
            else if (action === "pad") { demo.controllerFamily = "xbox"; demo.controllerCount++ }
            else if (action === "lost") demo.connected = false
            else if (action === "back") demo.connected = true
            else if (action === "lowbattery") demo.batteryPercent = 14
            else if (action === "b") demo.dismissNotification()
            else if (action === "hero") demo.shelf.upRequested()
            else if (action === "heroright") demo.hero.choose(1)
            else if (action === "sys") demo.shelf.upRequested()
            else if (action === "sysleft") demo.statusBar.move(-1)
            else if (action === "sysright") demo.statusBar.move(1)
            else if (action === "sysa") demo.statusBar.activate(demo.statusBar.selected)
            else if (action === "holdquit") demo.hero.quitHeld = true
            else if (action === "releasequit") demo.hero.releaseQuit()
            else if (action === "hold" || action === "release") {
                if (demo.options.opened) demo.options.pressing = action === "hold"
                else demo.shelf.pressing = action === "hold"
            }
        }
    }
}
