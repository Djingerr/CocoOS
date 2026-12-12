pragma Singleton
import QtQuick

// Sons de l'interface, par nom logique (docs/ui/cocoos/sounds/manifest.json ; le fichier joué
// pour chacun : SoundBank.files) : Sounds.play("sheet_open"), "nav_move", "nav_move_fast" (flèche
// maintenue, 11 par seconde au plus)… ; Sounds.stop("hold_fill") ; Sounds.ambiance("amb_veille")
// pour une boucle (fondu croisé), ambiance("") pour l'arrêter.
// Les anciens noms (« Ambiant ») restent valides par alias (SPEC §2).
// Coupés par défaut : c'est l'application (ConsoleHome) qui les active, pas le harnais ni les tests.
// played(name) est émis même sons coupés, avec le nom du pack (ou celui du `haptic` donné) :
// l'accueil en tire les vibrations de la manette (motion/haptics.json).
// Les sons eux-mêmes sont dans SoundBank.qml, chargé à part : si QtMultimedia
// manque sur la machine, l'interface fonctionne, simplement sans son.
QtObject {
    id: root

    property bool enabled: false
    property string wantedAmbiance: ""
    signal played(string name)

    // Ancien nom → nom du pack ("" : plus de son).
    readonly property var aliases: ({
        "move": "nav_move", "edge": "nav_edge", "open": "sheet_open", "close": "sheet_close",
        "tick": "focus_tick", "launch": "launch_start", "ready": "launch_ready",
        "toggle-on": "toggle_on", "toggle-off": "toggle_off", "hold": "hold_fill", "confirm": "hold_done",
        "notify": "notification", "detent": "slider_tick", "segment": "tab_switch",
        "boot-close": "", "boot-open": "boot"
    })
    function resolve(name) {
        return aliases[name] !== undefined ? aliases[name] : name
    }

    // `haptic` : le son dont la vibration accompagne celui-ci, s'il diffère (le saut de lettre
    // du carrousel sonne tab_switch et vibre comme une catégorie, category_next).
    function play(name, haptic) {
        name = resolve(name)
        if (name === "")
            return
        played(haptic || name)
        var b = bank.item as Object
        if (b)
            b.play(name)
    }
    function stop(name) {
        var b = bank.item as Object
        if (b)
            b.stop(resolve(name))
    }
    function ambiance(name) {
        wantedAmbiance = name || ""
        var b = bank.item as Object
        if (b)
            b.ambiance(wantedAmbiance)
    }

    readonly property Loader bank: Loader {
        active: root.enabled
        source: "SoundBank.qml"
        onLoaded: {
            var b = item as Object
            if (root.wantedAmbiance !== "" && b) b.ambiance(root.wantedAmbiance)
        }
    }
}
