import QtQuick
import QtMultimedia

// Les sons de l'interface (sounds/*.wav, pack « Mat C Grave » de cocoos_sons_grave/, déjà
// mastérisés : ne pas les renormaliser). Voir Sounds.qml. Le code joue des noms logiques
// (« select », « nav_edge »… : les vibrations de haptics.json y sont attachées) ; `files` dit
// quel fichier du pack sonne pour chacun. Les sons ponctuels et la boucle de connexion sont
// préchargés : ils doivent répondre tout de suite. Les ambiances (amb_*, 32 et 48 s) ne sont
// lues qu'à la demande.
// ponytail: QtMultimedia charge tout son moteur (FFmpeg, sondage VA-API). Si le démarrage
// en souffre sur la carte cible, les jouer par SDL (déjà lié à Moonlight) depuis un
// petit backend C++.
Item {
    id: bank

    // Nom logique → fichier du pack (sans .wav). Même table, pour ses sons, dans
    // backend/streammenu.cpp (SOUND_FILES).
    readonly property var files: ({
        // Navigation
        "nav_move": "nav_deplacement", "nav_move_fast": "nav_deplacement_rapide", "focus_tick": "nav_deplacement",
        "nav_edge": "nav_butee", "slider_limit": "nav_butee", "volume_limit": "nav_butee",
        "select": "nav_validation", "back": "nav_retour", "deny": "nav_erreur",
        "category_next": "nav_onglet", "category_prev": "nav_onglet", "tab_switch": "nav_onglet",
        "fiche_open": "nav_fiche_ouverture", "fiche_close": "nav_fiche_fermeture",
        "favorite_add": "nav_favori_ajout", "favorite_remove": "nav_favori_retrait",
        // Panneaux (centre de contrôle), menu en jeu, mélangeur
        "sheet_open": "cc_ouverture", "sheet_close": "cc_fermeture",
        "ingame_menu_open": "cc_ouverture", "ingame_menu_close": "jeu_retour_au_jeu",
        "mixer_open": "cc_mixeur_ouverture", "mixer_close": "cc_mixeur_fermeture",
        // Réglages
        "toggle_on": "reg_toggle_on", "toggle_off": "reg_toggle_off",
        "slider_tick": "reg_curseur_cran", "brightness_tick": "reg_curseur_cran", "volume_tick": "reg_volume_cran",
        "hold_fill": "reg_maintien_charge", "hold_done": "reg_maintien_valide",
        "key": "reg_clavier_touche", "key_delete": "reg_clavier_effacer",
        "mic_on": "micro_actif", "mic_off": "micro_coupe",
        // Jeu et PC
        "launch_start": "jeu_lancement", "launch_ready": "jeu_connexion_etablie", "quit_game": "jeu_quitter",
        "network_unstable": "jeu_connexion_perdue", "stream_restored": "jeu_reconnexion",
        "host_wake_send": "pc_reveil_envoye", "host_online": "pc_en_ligne", "host_unreachable": "pc_injoignable",
        "pairing_success": "pc_appairage_reussi", "connecting_loop": "pc_connexion_boucle",
        // Système
        "boot": "sys_demarrage", "shutdown": "sys_extinction", "sleep": "sys_veille", "wake": "sys_reveil",
        "idle_exit": "sys_reveil", "notification": "sys_notification", "battery_critical": "sys_batterie_faible",
        "charging_start": "sys_charge_branchee", "capture": "sys_capture", "library_ready": "sys_bibliotheque_prete",
        "controller_connected": "manette_connectee", "controller_disconnected": "manette_deconnectee",
        // Ambiances
        "amb_appairage": "amb_appairage", "amb_veille": "amb_veille"
    })
    readonly property var loops: ["connecting_loop"]
    readonly property var preloaded: Object.keys(files).filter(function(n) { return n.indexOf("amb_") !== 0 })
    readonly property var oneShots: preloaded.filter(function(n) { return loops.indexOf(n) < 0 })
    function file(name) { return "sounds/" + (files[name] || name) + ".wav" }

    property var effects: ({})
    // Dernier départ de chaque FICHIER (nav_move et focus_tick jouent le même).
    property var lastStart: ({})

    // Un même fichier ne repart pas plus de 11 fois par seconde, comme la flèche maintenue.
    // La molette, le pavé tactile ou le survol à la souris font des dizaines de pas par seconde :
    // relancé à chaque pas, le son (~0,27 s) était coupé net en boucle (grésillement) et ses
    // deux lecteurs s'additionnaient (saturation). Rend false quand le son est sauté.
    function play(name) {
        var effect = effects[name]
        if (!effect) {
            console.warn("SoundBank : son inconnu", name)
            return false
        }
        var f = files[name] || name
        var now = Date.now()
        if (now - (lastStart[f] || 0) < Theme.navFastInterval)
            return false
        lastStart[f] = now
        if (effect.playing)
            effect.stop()
        effect.play()
        return true
    }
    function stop(name) {
        var effect = effects[name]
        if (effect)
            effect.stop()
    }

    Instantiator {
        model: bank.preloaded
        delegate: SoundEffect {
            source: bank.file(modelData)
            volume: Math.min(1, Theme.soundVolume)
            loops: bank.loops.indexOf(modelData) >= 0 ? SoundEffect.Infinite : 1
        }
        onObjectAdded: function(index, object) { bank.effects[bank.preloaded[index]] = object }
    }

    // --- Ambiances : boucles sans couture, en fondu croisé entre deux lecteurs ---
    property string currentAmbiance: ""
    property SoundEffect current: null
    property SoundEffect fading: null
    SoundEffect { id: ambA; loops: SoundEffect.Infinite; volume: 0 }
    SoundEffect { id: ambB; loops: SoundEffect.Infinite; volume: 0 }
    NumberAnimation { id: fadeIn; property: "volume"; duration: Theme.ambianceFadeIn; easing.type: Easing.InOutSine }
    NumberAnimation {
        id: fadeOut; property: "volume"; to: 0; duration: Theme.ambianceFadeOut; easing.type: Easing.InOutSine
        onFinished: if (bank.fading && bank.fading !== bank.current) bank.fading.stop()
    }

    function ambiance(name) {
        if (name === currentAmbiance)
            return
        if (current) {
            if (fadeIn.running && fadeIn.target === current)
                fadeIn.stop()
            if (fadeOut.running && fading && fading !== current)
                fading.stop()
            fading = current
            fadeOut.target = current
            fadeOut.from = current.volume
            fadeOut.restart()
        }
        currentAmbiance = name
        if (!name) {
            current = null
            return
        }
        var next = (current === ambA || (fadeOut.running && fading === ambA)) ? ambB : ambA
        if (fadeOut.running && fading === next) {
            fadeOut.stop()
            fading = null
        }
        next.source = file(name)
        next.volume = 0
        next.play()
        fadeIn.target = next
        fadeIn.from = 0
        fadeIn.to = Theme.soundVolume
        fadeIn.restart()
        current = next
    }
}
