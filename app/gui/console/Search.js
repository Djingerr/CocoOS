.pragma library

// Recherche dans la bibliothèque (SearchScreen) : titres, éditeurs et genres. Les jeux sont au
// format GameInfo du Companion (name, developers, publishers, genres, releaseDate) ; la casse et
// les accents ne comptent pas.

// « Élden  » → « elden » : minuscules, sans accents.
function normalize(s) {
    return String(s || "").normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase()
}

// Les jeux qui répondent à `query`, du plus pertinent au moins : le titre commence par la
// recherche, puis la contient, puis un studio ou un genre la contient. Chaque résultat :
// { index (dans `games`), name, hit (lettres du début du titre à souligner), why (pourquoi) }.
function results(games, query) {
    var q = normalize(query).trim()
    if (q === "") return []
    var found = []
    games.forEach(function(g, index) {
        var title = normalize(g.name)
        var studios = (g.developers || []).concat(g.publishers || [])
        var studio = studios.filter(function(s) { return normalize(s).indexOf(q) >= 0 })[0]
        var genre = (g.genres || []).filter(function(s) { return normalize(s).indexOf(q) >= 0 })[0]
        var feature = featuresOf(g).filter(function(s) { return normalize(s).indexOf(q) === 0 })[0]
        var year = /^(\d{4})/.exec(g.releaseDate || "")
        var r = title.indexOf(q) === 0
                ? { rank: 0, hit: q.length, why: [studios[0] || "", year ? year[1] : ""].filter(Boolean).join(" · ") }
              : title.indexOf(q) > 0 ? { rank: 1, hit: 0, why: qsTr("titre contient « %1 »").arg(query.trim()) }
              : studio ? { rank: 2, hit: 0, why: qsTr("studio : %1").arg(studio) }
              : genre ? { rank: 3, hit: 0, why: qsTr("genre : %1").arg(genre.toLowerCase()) }
              : feature ? { rank: 3, hit: 0, why: feature }
              : null
        if (r) found.push({ index: index, name: g.name, hit: r.hit, why: r.why, rank: r.rank })
    })
    // Ordre indépendant de la locale du système (C.UTF-8 sur une image minimale trie autrement) :
    // noms comparés sans accents ni casse.
    return found.sort(function(a, b) {
        var x = normalize(a.name), y = normalize(b.name)
        return a.rank - b.rank || (x < y ? -1 : x > y ? 1 : 0)
    })
}

// Suggestions pour compléter la recherche : les mots des titres qui commencent par elle, puis
// les titres entiers (« ho » → hollow, horizon, hollow knight), `max` au plus.
function suggestions(games, query, max) {
    var q = normalize(query).trim()
    if (q === "") return []
    var words = [], titles = []
    games.forEach(function(g) {
        var name = String(g.name || "").toLowerCase()
        name.split(/[\s:’'\-]+/).forEach(function(w) {
            if (normalize(w).indexOf(q) === 0 && normalize(w) !== q && words.indexOf(w) < 0) words.push(w)
        })
        if (normalize(name).indexOf(q) === 0 && name.indexOf(" ") > 0 && titles.indexOf(name) < 0) titles.push(name)
    })
    return words.concat(titles.filter(function(t) { return words.indexOf(t) < 0 })).slice(0, max || 3)
}

// Ce que le jeu permet (GameInfo.features, fiche Steam Store du Companion), dans cet ordre :
// recherché comme un genre et proposé en pastille. « solo » et « controller-partial » ne disent rien.
function featureNames() {
    return { coop: qsTr("Coop"), local: qsTr("Écran partagé"), multiplayer: qsTr("Multijoueur"), controller: qsTr("Manette") }
}
function featuresOf(g) {
    var names = featureNames()
    return Object.keys(names).filter(function(k) { return (g.features || []).indexOf(k) >= 0 })
                             .map(function(k) { return names[k] })
}
// Les possibilités qu'a au moins un jeu de `games`, dans l'ordre de featureNames.
function topFeatures(games) {
    var names = featureNames(), present = {}
    ;(games || []).forEach(function(g) { (g.features || []).forEach(function(f) { present[f] = true }) })
    return Object.keys(names).filter(function(k) { return present[k] }).map(function(k) { return names[k] })
}

// Parcourir par genre : les `max` genres les plus fréquents de `games` (à égalité, par nom),
// sous leur graphie la plus courante.
function topGenres(games, max) {
    var count = {}, label = {}
    ;(games || []).forEach(function(g) {
        (g.genres || []).forEach(function(genre) {
            var key = normalize(genre).trim()
            if (key === "") return
            count[key] = (count[key] || 0) + 1
            if (!label[key]) label[key] = String(genre).trim()
        })
    })
    return Object.keys(count).sort(function(a, b) { return count[b] - count[a] || a.localeCompare(b) })
                 .slice(0, max).map(function(k) { return label[k] })
}

// « Jeu au hasard » : l'index d'un jeu installé (pas un logiciel) de `games`, -1 s'il n'y en a
// pas. rnd : un tirage dans [0, 1) (Math.random par défaut).
function randomIndex(games, rnd) {
    var pool = []
    games.forEach(function(g, i) { if (g.installed !== false && !g.utility) pool.push(i) })
    if (pool.length === 0) return -1
    return pool[Math.floor((rnd || Math.random)() * pool.length) % pool.length]
}

// Les recherches récentes : `query` en tête, sans doublon, `max` au plus.
function remember(recent, query, max) {
    var q = String(query || "").trim()
    if (q === "") return recent
    return [q].concat(recent.filter(function(r) { return normalize(r) !== normalize(q) })).slice(0, max || 3)
}
