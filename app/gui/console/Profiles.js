.pragma library

// Profils CocoOS (« Qui joue ? ») : chacun garde ses favoris, ses jeux récents, ses jeux masqués,
// son apparence et sa qualité de flux. Les valeurs du profil actif vivent dans `consoleConfig`
// (rien d'autre à changer dans l'interface) ; celles des autres sont rangées dans `store`
// ({ id: { clé: valeur } }). Changer de profil range les unes et charge les autres. Fonctions
// pures, testées dans docs/ui/ambiant/harness/tst_Profiles.qml.

var KEYS = ["favorites", "recentGames", "recentSearches", "hiddenGames", "lastGame",
            "appearance", "accent", "streamProfile", "gameProfiles"]
var DEFAULTS = { favorites: "[]", recentGames: "{}", recentSearches: "[]", hiddenGames: "[]", lastGame: "",
                 appearance: "dark", accent: "#F2802A", streamProfile: "balanced", gameProfiles: "{}" }

function copy(value) { return JSON.parse(JSON.stringify(value || {})) }

// Range les valeurs actuelles (`current`, celles de `from`) et rend celles de `to` :
// { store, values }. Un profil jamais rangé prend les valeurs par défaut.
function swap(store, from, current, to) {
    var next = copy(store)
    var saved = {}
    KEYS.forEach(function(k) { saved[k] = current[k] })
    next[from] = saved
    var target = next[to] || {}
    var values = {}
    KEYS.forEach(function(k) { values[k] = target[k] !== undefined ? target[k] : DEFAULTS[k] })
    delete next[to]                       // (le profil actif est dans consoleConfig)
    return { store: next, values: values }
}

// Un nouveau profil : les valeurs par défaut, sauf la qualité du flux, qui tient au réseau et à
// l'écran de la console plus qu'à la personne.
function fresh(store, id, current) {
    var next = copy(store)
    var values = copy(DEFAULTS)
    values.streamProfile = current.streamProfile || DEFAULTS.streamProfile
    next[id] = values
    return next
}

// L'id d'un nouveau profil : p1, p2…, jamais un id déjà pris.
function nextId(list) {
    var n = 1
    while (list.some(function(p) { return p.id === "p" + n })) n++
    return "p" + n
}

// Sans le profil `id` (jamais le dernier, ni l'actif : à l'appelant de vérifier).
function remove(list, store, id) {
    var next = copy(store)
    delete next[id]
    return { list: list.filter(function(p) { return p.id !== id }), store: next }
}

// La lettre d'un profil sans photo : l'initiale de son nom, en majuscule.
function initial(name) {
    var t = (name || "").trim()
    return t === "" ? "?" : t.charAt(0).toUpperCase()
}

// Le profil `id` avec ces changements (nom, photo…) ; la liste d'origine n'est pas touchée.
function update(list, id, changes) {
    return list.map(function(p) { return p.id === id ? Object.assign({}, p, changes) : p })
}

// Le code à 4 chiffres d'un profil, gardé haché (avec l'id du profil) : un verrou de famille,
// pas une sécurité (10 000 codes possibles).
function pinHash(id, pin) { return Qt.md5("cocoos-profile:" + id + ":" + pin) }
function hasPin(profile) { return !!profile && typeof profile.pin === "string" && profile.pin !== "" }
function checkPin(profile, pin) { return hasPin(profile) && profile.pin === pinHash(profile.id, pin) }
function validPin(pin) { return /^[0-9]{4}$/.test(pin) }
