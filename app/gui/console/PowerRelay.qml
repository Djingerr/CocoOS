import QtQuick

// Le relais d'alimentation : un petit ordinateur (Raspberry Pi avec LAN Panel) sur le réseau du PC, qui
// l'allume (Wake-on-LAN local) et l'éteint (arrêt normal de Windows) à la demande de la console. Il sert
// surtout loin de la maison : le paquet de réveil de la console ne sort pas de son propre réseau.
// Une demande à la fois. Aucune dépendance Moonlight.
QtObject {
    id: root

    property string address: ""          // « dietpi », « 192.168.1.5:8080 »
    property string machine: ""          // le nom du PC dans LAN Panel
    readonly property bool ready: address !== "" && machine !== ""

    // done(ok) : le relais a accepté la demande (pas encore : le PC l'a suivie).
    function wake(done) { send("POST", address, "/wake/" + encodeURIComponent(machine), done) }
    function shutdown(done) { send("POST", address, "/shutdown/" + encodeURIComponent(machine), done) }
    // done([{ name, on }]) : les machines que connaît le relais à `address` ; null s'il n'y a pas de relais.
    function machines(address, done) {
        send("GET", address, "/api/status", function(ok, body) {
            var list = null
            try { list = JSON.parse(body).machines } catch (e) { }
            done(ok && Array.isArray(list)
                 ? list.filter(function(m) { return m && m.name }).map(function(m) { return { name: m.name, on: m.status === "ON" } })
                 : null)
        })
    }
    // L'adresse saisie, sans « http:// » ni « / » ; vide si ce n'en est pas une.
    function clean(text) {
        var m = /^\s*(?:http:\/\/)?([a-z0-9][a-z0-9._-]*(?::\d{1,5})?)\/?\s*$/i.exec(text)
        return m ? m[1].toLowerCase() : ""
    }

    property var abandon: null           // clôt la demande en cours, sans réponse
    property Timer guard: Timer { interval: Theme.relayTimeout; onTriggered: if (root.abandon) root.abandon() }
    // (remplacé par les tests)
    property var send: function(method, address, path, done) {
        if (abandon) abandon()
        var xhr = new XMLHttpRequest(), settled = false
        var finish = function(ok, body, status) {      // (`xhr.status` n'est pas lisible avant la réponse)
            if (settled) return
            settled = true
            abandon = null
            guard.stop()
            if (!ok) console.warn("[console-ui] Relais : " + method + " " + path + " sans succès (" + status + ")")
            done(ok, body)
        }
        abandon = function() { finish(false, "", "pas de réponse"); xhr.abort() }
        xhr.onreadystatechange = function() {
            if (xhr.readyState === XMLHttpRequest.DONE) finish(xhr.status === 200, xhr.responseText, "HTTP " + xhr.status)
        }
        xhr.open(method, "http://" + address + path)
        xhr.setRequestHeader("Accept", "application/json")
        guard.restart()
        xhr.send()
    }
}
