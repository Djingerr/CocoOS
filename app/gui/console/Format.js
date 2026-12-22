.pragma library

// Mise en forme, pour l'accueil et la fiche du jeu, des données de bibliothèque reçues
// du HostCompanion (GameInfo), et de la qualité du réseau vers le PC.

var SOURCES = {
    steam: "Steam", epic: "Epic Games", gog: "GOG", ea: "EA", battlenet: "Battle.net",
    ubisoft: "Ubisoft Connect", xbox: "Xbox", amazon: "Amazon Games", itchio: "itch.io"
}

// « steam » → « Steam » ; une source inconnue est simplement mise en capitale.
function sourceName(source) {
    if (!source) return ""
    return SOURCES[source] || source.charAt(0).toUpperCase() + source.slice(1)
}

// « 412 h de jeu », « 35 min de jeu » ; vide si le jeu n'a (presque) pas été joué.
function playtime(seconds) {
    if (!seconds || seconds < 60) return ""
    if (seconds < 3600) return qsTr("%1 min de jeu").arg(Math.floor(seconds / 60))
    return qsTr("%1 h de jeu").arg(Math.floor(seconds / 3600))
}

function startOfDay(date) {
    return new Date(date.getFullYear(), date.getMonth(), date.getDate())
}

function pad(n) {
    return (n < 10 ? "0" : "") + n
}

// Dernière session, relativement à `now` : « Aujourd'hui, 21:30 », « Hier, 23:40 »,
// « Il y a 4 jours », « Il y a 3 semaines », « Il y a 2 mois », « Il y a 1 an ».
// `iso` est une date locale sans fuseau (« 2026-06-01T21:30:00 ») ; vide si jamais joué.
function lastPlayed(iso, now) {
    var m = /^(\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d)/.exec(iso || "")
    if (!m) return ""
    var then = new Date(+m[1], +m[2] - 1, +m[3], +m[4], +m[5])
    // Jours de calendrier (arrondi : une journée de changement d'heure fait 23 ou 25 h).
    var days = Math.round((startOfDay(now) - startOfDay(then)) / 86400000)
    var time = pad(then.getHours()) + ":" + pad(then.getMinutes())
    if (days <= 0) return qsTr("Aujourd'hui, %1").arg(time)
    if (days === 1) return qsTr("Hier, %1").arg(time)
    if (days < 14) return qsTr("Il y a %1 jours").arg(days)
    if (days < 60) return qsTr("Il y a %1 semaines").arg(Math.floor(days / 7))
    if (days < 365) return qsTr("Il y a %1 mois").arg(Math.floor(days / 30))
    var years = Math.floor(days / 365)
    return years === 1 ? qsTr("Il y a 1 an") : qsTr("Il y a %1 ans").arg(years)
}

// --- Fiche du jeu (GamePage) ---

// Ligne sous le titre de la fiche : « 2011 · Bac à sable, Survie » (année, genres).
function ficheMeta(info) {
    var year = /^(\d{4})/.exec(info.releaseDate || "")
    var genres = (info.genres || []).slice(0, 3).join(", ")
    return [year ? year[1] : "", genres].filter(Boolean).join(" · ")
}

// Chiffres de la fiche : temps de jeu (« Jamais joué » s'il est nul, CasLimites) et taille
// installée (`size` : « 1,2 Go », déjà mis en forme). La note critique n'est pas dans l'API.
function ficheStats(info, size) {
    var stats = []
    var seconds = info.playtimeSeconds || 0
    if (seconds >= 3600)
        stats.push({ value: "" + Math.round(seconds / 3600), unit: qsTr("h"), label: qsTr("Temps de jeu") })
    else if (seconds > 0)
        stats.push({ value: "" + Math.max(1, Math.round(seconds / 60)), unit: qsTr("min"), label: qsTr("Temps de jeu") })
    else
        stats.push({ text: qsTr("Jamais joué"), label: qsTr("Temps de jeu") })
    var parts = /^(.*\S)\s+(\S+)$/.exec(size || "")
    if (parts)
        stats.push({ value: parts[1], unit: parts[2], label: qsTr("Taille installée") })
    return stats
}

// Faits de la fiche, sous le filet : studio, date de sortie, bibliothèque, dernière session.
function ficheDetails(info, locale, now) {
    var m = /^(\d{4})-(\d\d)-(\d\d)/.exec(info.releaseDate || "")
    var list = [
        { label: qsTr("Développeur"), value: (info.developers || [])[0] || "" },
        { label: qsTr("Sortie"), value: m ? new Date(+m[1], +m[2] - 1, +m[3]).toLocaleDateString(locale, "d MMMM yyyy") : "" },
        { label: qsTr("Bibliothèque"), value: sourceName(info.source) },
        { label: qsTr("Dernière session"), value: lastPlayed(info.lastPlayed, now) }
    ]
    return list.filter(function(f) { return f.value !== "" })
}

// Description Playnite (HTML brut, souvent celle de Steam) → texte simple : les blocs et
// les <br> deviennent des retours à la ligne, les <li> des puces, les autres balises
// (images comprises) tombent, les entités sont décodées en une passe, et les lignes vides
// d'affilée se réduisent à une seule. La sortie est du texte brut, à afficher en Text.PlainText.
function plainText(html) {
    if (!html) return ""
    var named = { amp: "&", lt: "<", gt: ">", quot: "\"", apos: "'", nbsp: " " }
    return html
        .replace(/<\s*br\s*\/?>/gi, "\n")
        .replace(/<\s*li[^>]*>/gi, "\n• ")
        .replace(/<\s*\/\s*(p|div|h[1-6]|ul|ol)\s*>/gi, "\n")
        .replace(/<[^>]*>/g, "")
        .replace(/&(#\d+|amp|lt|gt|quot|apos|nbsp);/g, function(e, name) {
            return name.charAt(0) === "#" ? String.fromCharCode(+name.slice(1)) : named[name]
        })
        .split("\n").map(function(line) { return line.trim() }).join("\n")
        .replace(/\n{3,}/g, "\n\n")
        .trim()
}

// La classification d'âge à afficher : le PEGI d'abord (console européenne), sinon la première.
function ageRating(ratings) {
    var list = ratings || []
    var pegi = list.filter(function(r) { return /^PEGI/i.test(r) })
    return pegi.length > 0 ? pegi[0] : (list[0] || "")
}

// Faits de la fiche : deux genres au plus, l'année de sortie, la classification d'âge.
function facts(info) {
    var list = (info.genres || []).slice(0, 2)
    var year = /^(\d{4})/.exec(info.releaseDate || "")
    if (year) list.push(year[1])
    var rating = ageRating(info.ageRatings)
    if (rating) list.push(rating)
    return list
}

// Méta sous le titre de l'accueil CocoOS : « Mojang Studios · 2011 · Bac à sable » (le studio,
// l'année de sortie, le premier genre). Un champ absent n'y est pas (CasLimites).
function meta(info) {
    var studio = (info.developers || [])[0] || (info.publishers || [])[0] || ""
    var year = /^(\d{4})/.exec(info.releaseDate || "")
    return [studio, year ? year[1] : "", (info.genres || [])[0] || ""].filter(Boolean)
}

// L'éditeur (libellé d'une jaquette composée), sinon le studio.
function publisher(info) {
    return (info.publishers || [])[0] || (info.developers || [])[0] || ""
}

// La pastille PEGI de l'accueil : seulement une classification PEGI ; aucune sinon.
function pegi(ratings) {
    return (ratings || []).filter(function(r) { return /^PEGI/i.test(r) })[0] || ""
}

// Développeurs puis éditeurs, sans doublon : « FromSoftware · Bandai Namco ».
function credits(info) {
    var names = []
    ;(info.developers || []).concat(info.publishers || []).forEach(function(n) {
        if (n && names.indexOf(n) < 0) names.push(n)
    })
    return names.join(" · ")
}

// Qualité du réseau vers le PC pour du streaming : "good", "fair", "poor", ou ""
// sans mesure. Latence (aller-retour) et gigue en ms, -1 si inconnues.
function networkQuality(latencyMs, jitterMs) {
    if (latencyMs < 0) return ""
    var jitter = Math.max(0, jitterMs)
    if (latencyMs <= 20 && jitter <= 5) return "good"
    if (latencyMs <= 50 && jitter <= 15) return "fair"
    return "poor"
}

// Temps restant de la batterie : « 3 h 05 », « 45 min » ; vide sans estimation.
function duration(minutes) {
    if (minutes === undefined || minutes < 0) return ""
    minutes = Math.round(minutes)
    if (minutes < 60) return qsTr("%1 min").arg(Math.max(1, minutes))
    var m = minutes % 60
    return m === 0 ? qsTr("%1 h").arg(Math.floor(minutes / 60))
                   : qsTr("%1 h %2").arg(Math.floor(minutes / 60)).arg(pad(m))
}

// Nombre à une décimale, au séparateur de la langue (« 8,4 », « 8.4 » en anglais) ; « 12 » rond.
function decimal(value) {
    var rounded = Math.round(value * 10) / 10
    // Séparateur décimal (anglais : un point).
    return String(rounded).replace(".", qsTr(","))
}

// STEAM_ACCOUNT_MISMATCH (HostCompanion protocol.md §2, /v1/downloads) : le client Steam du PC est
// connecté à un autre compte que celui de la bibliothèque. Les noms (affichés par Steam, facultatifs)
// viennent du PC : sans « < » ni « > », que le texte du dialogue prendrait pour du texte riche.
function steamAccountMismatch(details) {
    var clean = function(name) { return name ? String(name).replace(/[<>]/g, "").trim() : "" }
    var library = clean(details && details.libraryAccount)
    var steam = clean(details && details.steamAccount)
    if (steam && library)
        return qsTr("Steam est connecté avec le compte « %1 » sur le PC. Connectez-vous avec le compte « %2 » pour télécharger ce jeu.").arg(steam).arg(library)
    if (steam)
        return qsTr("Steam est connecté avec le compte « %1 » sur le PC. Connectez-vous avec le compte de votre bibliothèque pour télécharger ce jeu.").arg(steam)
    if (library)
        return qsTr("Steam est connecté avec un autre compte sur le PC. Connectez-vous avec le compte « %1 » pour télécharger ce jeu.").arg(library)
    return qsTr("Steam est connecté avec un autre compte sur le PC. Connectez-vous avec le compte de votre bibliothèque pour télécharger ce jeu.")
}

// Pourquoi un téléchargement a échoué (HostCompanion protocol.md §2 « /v1/downloads » et §3
// DOWNLOAD_STATE `error`) : un refus REST (`downloadFailed`) ou un CANCELLED avec erreur (WS).
// `name` : le jeu ; `host` : le PC (STEAM_UNAVAILABLE seulement). Code inconnu : message général,
// qui ne propose A que si ce jeu est le sélectionné (`selected`) : sinon A lancerait un autre jeu.
function downloadError(code, name, host, selected) {
    var table = {
        EPIC_NOT_LOGGED_IN: qsTr("Connectez votre compte Epic sur le PC pour télécharger %1.").arg(name),
        GOG_NOT_LOGGED_IN: qsTr("Connectez votre compte GOG sur le PC pour télécharger %1.").arg(name),
        NOT_ENOUGH_SPACE: qsTr("Pas assez de place sur le PC pour %1.").arg(name),
        EPIC_GAME_NOT_FOUND: qsTr("%1 n'est pas disponible sur ce compte.").arg(name),
        GOG_GAME_NOT_AVAILABLE: qsTr("%1 n'est pas disponible sur ce compte.").arg(name),
        EPIC_THIRD_PARTY_STORE: qsTr("%1 s'installe par un autre lanceur que celui d'Epic.").arg(name),
        STEAM_BUSY: qsTr("Steam ne s'est pas fermé sur le PC."),
        STEAM_INSTALL_FAILED: qsTr("Le téléchargement de %1 n'a pas pu démarrer.").arg(name),
        SESSION_ACTIVE: qsTr("Quittez le jeu en cours avant de télécharger %1.").arg(name),
        STEAM_UNAVAILABLE: qsTr("Steam est introuvable sur %1.").arg(host),
        DOWNLOAD_BUSY: qsTr("Un autre téléchargement de ce magasin est en cours."),
        EPIC_UNAVAILABLE: qsTr("Le PC ne sait pas encore télécharger ce jeu."),
        GOG_UNAVAILABLE: qsTr("Le PC ne sait pas encore télécharger ce jeu.")
    }
    if (table.hasOwnProperty(code)) return table[code]
    return selected ? qsTr("Le téléchargement de %1 a échoué. Réessayez avec A.").arg(name)
                    : qsTr("Le téléchargement de %1 a échoué.").arg(name)
}

// Pourquoi une désinstallation a été refusée (POST /v1/games/{id}/uninstall) ; sinon message général.
function uninstallError(code, name, host) {
    var table = {
        NOT_UNINSTALLABLE: qsTr("%1 ne peut pas être désinstallé depuis la console (fermez le lanceur Epic sur le PC, ou le jeu est protégé).").arg(name),
        DOWNLOAD_BUSY: qsTr("Attendez la fin du téléchargement en cours."),
        SESSION_ACTIVE: qsTr("Quittez %1 avant de le désinstaller.").arg(name),
        STEAM_UNAVAILABLE: qsTr("Steam est introuvable sur %1.").arg(host)
    }
    return table.hasOwnProperty(code) ? table[code] : qsTr("La désinstallation de %1 a échoué.").arg(name)
}
