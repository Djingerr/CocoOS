.pragma library

// L'étagère de l'accueil : quelles apps du PC y figurent, et dans quel ordre.
// Logique pure, testée dans docs/ui/ambiant/harness/tst_Library.qml.

// Apps qu'Apollo / Sunshine (ou l'utilisateur) déclarent et qui ne sont pas des
// jeux. Noms en minuscules.
var UTILITIES = [
    "desktop", "low res desktop", "steam big picture", "virtual display",
    "playnite", "playnite fullscreen", "terminate",
    "obs studio", "obs studio (64bit)"
]

function isUtility(name) {
    return UTILITIES.indexOf((name || "").trim().toLowerCase()) >= 0
}

// Entrées de la bibliothèque Steam qui ne sont pas des jeux à lancer : serveurs de test
// (« Paladins Public Test »), serveurs dédiés, outils de développement. Jamais sur l'étagère.
var HIDDEN = /\b(public test|test server|dedicated server|sdk|playtest)\b/i

function isHidden(name) {
    return HIDDEN.test(name || "")
}

// apps : [{ name, … }] ; lastPlayed(name) : date de la dernière partie en ms, 0 si jamais joué.
// Ordre : du plus récent au plus ancien, puis les jamais joués par nom. Les favoris ont leur
// onglet (CocoOS) : ils ne passent plus en tête, le carrousel ne saute pas quand on en ajoute un.
// Les utilitaires restent dans la liste : `collection` les range dans « Apps ».
function order(apps, lastPlayed) {
    var list = apps.slice()
    var played = list.map(function(a) { return lastPlayed(a.name) })
    var index = list.map(function(a, i) { return i })
    index.sort(function(i, j) {
        if (played[i] !== played[j]) return played[j] - played[i]
        return list[i].name.localeCompare(list[j].name)
    })
    return index.map(function(i) { return list[i] })
}

// Les jeux du Companion qui ne sont pas (encore) des apps du PC, pour la fin de l'étagère :
// téléchargeables, ou tout juste téléchargés (installés, présents dans `downloads`) dont
// l'app n'est pas encore arrivée (Moonlight relit la liste d'apps toutes les ~30 s). Un jeu
// installé SANS téléchargement récent n'y figure jamais : liste d'apps vide = PC injoignable,
// pas des jeux à montrer. games : CompanionClient.games() ; appNames : noms des apps du PC ;
// downloads : gameId → téléchargement connu. Une vignette par nom (l'étagère se synchronise
// par nom), ceux en téléchargement d'abord, puis par nom.
function pendingTiles(games, appNames, downloads) {
    var taken = {}
    appNames.forEach(function(n) { taken[(n || "").toLowerCase()] = true })
    var tiles = games.filter(function(g) {
        var key = (g.name || "").toLowerCase()
        if (key === "" || taken[key] || isUtility(g.name) || isHidden(g.name) || g.isApplication
                || !(g.downloadable || g.isInstalled && downloads[g.id]))
            return false
        taken[key] = true
        return true
    })
    var active = function(g) { return downloads[g.id] ? 0 : 1 }
    return tiles.sort(function(a, b) {
        return active(a) - active(b) || a.name.localeCompare(b.name)
    })
}

// Aligne `model` (un ListModel) sur `items` (objets portant au moins `name`) en
// déplaçant, insérant et supprimant le moins possible : les vignettes déjà
// présentes gardent leur délégué (pas de rechargement d'image ni de clignotement).
function sync(model, items) {
    for (var i = 0; i < items.length; i++) {
        var j = i
        while (j < model.count && model.get(j).name !== items[i].name)
            j++
        if (j === model.count) {
            // Tout le reste est à ajouter au bout (premier remplissage) : en une fois, sinon chaque ajout
            // refait la place de toutes les vignettes déjà là.
            if (i === model.count) {
                model.append(items.slice(i))
                return
            }
            model.insert(i, items[i])
            continue
        }
        if (j !== i)
            model.move(j, i, 1)
        for (var key in items[i]) {
            if (model.get(i)[key] !== items[i][key])
                model.setProperty(i, key, items[i][key])
        }
    }
    if (model.count > items.length)
        model.remove(items.length, model.count - items.length)
}

// Catégories de l'accueil (onglets CocoOS) : "all" (les jeux, dans l'ordre de `order`),
// "installed" (les mêmes sans les téléchargeables), "favorites" (les épinglés), "recent" (déjà joués, du plus récent au plus ancien), "unplayed" (installés, jamais lancés), "apps"
// (les utilitaires d'Apollo / Sunshine, par nom). Sans aucun jeu, « Tout » montre les
// utilitaires (sinon la console ne servirait à rien). items : vignettes ({ name, favorite, … }) ;
// lastPlayed(name) : date de la dernière partie en ms.
function collection(items, kind, lastPlayed) {
    var apps = items.filter(function(a) { return a.utility || isUtility(a.name) })
    if (kind === "apps")
        return apps.sort(function(a, b) { return a.name.trim().localeCompare(b.name.trim()) })
    var games = items.filter(function(a) { return !(a.utility || isUtility(a.name)) })
    var base = games.length > 0 ? games : items
    if (kind === "installed")
        return base.filter(function(a) { return !a.pending })
    if (kind === "favorites")
        return base.filter(function(a) { return a.favorite })
    if (kind === "unplayed")             // « À découvrir » : installés, jamais lancés
        return base.filter(function(a) { return !a.pending && !(lastPlayed(a.name) > 0) })
    if (kind === "recent")
        return base.filter(function(a) { return lastPlayed(a.name) > 0 })
                   .sort(function(a, b) { return lastPlayed(b.name) - lastPlayed(a.name) })
    return base
}

// Les onglets à montrer : « Tout » et « Favoris » toujours (Favoris vide a son état,
// EtatFavorisVide), « Récents » et « Apps » s'ils ont quelque chose, « Installés » s'il diffère
// de « Tout » (des jeux à télécharger sont affichés), « À découvrir » s'il diffère d'« Installés ».
function collections(items, lastPlayed) {
    return ["all", "installed", "favorites", "recent", "unplayed", "apps"].filter(function(kind) {
        if (kind === "installed")
            return items.some(function(a) { return a.pending })
        if (kind === "unplayed") {           // seulement s'il dit autre chose qu'« Installés »
            var n = collection(items, kind, lastPlayed).length
            return n > 0 && n < collection(items, "installed", lastPlayed).length
        }
        return kind === "all" || kind === "favorites" || collection(items, kind, lastPlayed).length > 0
    })
}

// Les favoris une fois `name` épinglé (il passe en tête) ou détaché.
function toggled(favorites, name) {
    var rest = favorites.filter(function(n) { return n !== name })
    return rest.length < favorites.length ? rest : [name].concat(rest)
}

// Lecture tolérante d'un réglage stocké en JSON.
function parse(json, fallback) {
    try {
        var value = JSON.parse(json)
        var sameType = value !== null && typeof value === typeof fallback
                       && Array.isArray(value) === Array.isArray(fallback)
        return sameType ? value : fallback
    } catch (e) {
        return fallback
    }
}

// Noms (en minuscules) des jeux que le PC n'a plus mais qu'il peut retélécharger : la liste d'apps
// de Moonlight garde encore leur app jusqu'à 30 s, l'étagère les montre tout de suite « à
// télécharger ». Un homonyme installé (autre boutique) suffit à garder l'app.
function removedNames(games) {
    var gone = {}, kept = {}
    games.forEach(function(g) {
        var key = (g.name || "").toLowerCase()
        if (g.isInstalled !== false) kept[key] = true
        else if (g.downloadable) gone[key] = true
    })
    Object.keys(kept).forEach(function(key) { delete gone[key] })
    return gone
}
