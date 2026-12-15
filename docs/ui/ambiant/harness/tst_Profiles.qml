import QtQuick
import QtTest
import "../../../../app/gui/console/Profiles.js" as Profiles

TestCase {
    name: "Profiles"

    function current(favorites) {
        var v = JSON.parse(JSON.stringify(Profiles.DEFAULTS))
        v.favorites = favorites
        return v
    }

    function test_swapKeepsEachProfile() {
        var store = Profiles.fresh({}, "p2", current("[\"A\"]"))
        compare(store.p2.favorites, "[]")                       // nouveau : rien
        var r = Profiles.swap(store, "p1", current("[\"Moi\"]"), "p2")
        compare(r.values.favorites, "[]")
        compare(r.store.p1.favorites, "[\"Moi\"]")               // rangé
        verify(r.store.p2 === undefined)                         // l'actif est ailleurs
        var back = Profiles.swap(r.store, "p2", current("[\"Ami\"]"), "p1")
        compare(back.values.favorites, "[\"Moi\"]")
        compare(back.store.p2.favorites, "[\"Ami\"]")
    }

    function test_freshKeepsTheStreamQuality() {
        var v = current("[]")
        v.streamProfile = "saver"
        compare(Profiles.fresh({}, "p2", v).p2.streamProfile, "saver")
        compare(Profiles.fresh({}, "p2", v).p2.accent, Profiles.DEFAULTS.accent)
    }

    function test_idsAndRemoval() {
        var list = [ { id: "p1", name: "A" }, { id: "p3", name: "B" } ]
        compare(Profiles.nextId(list), "p2")
        var r = Profiles.remove(list, { p3: {} }, "p3")
        compare(r.list.length, 1)
        verify(r.store.p3 === undefined)
    }

    function test_initialAndUpdate() {
        compare(Profiles.initial("  élodie"), "É")
        compare(Profiles.initial(""), "?")
        var list = [ { id: "p1", name: "A" }, { id: "p2", name: "B" } ]
        var next = Profiles.update(list, "p2", { photo: "x.jpg" })
        compare(next[1].photo, "x.jpg")
        compare(next[1].name, "B")
        verify(list[1].photo === undefined)
    }

    function test_pin() {
        var p = { id: "p2", name: "Léa" }
        verify(!Profiles.hasPin(p))
        verify(!Profiles.checkPin(p, "0000"))                     // sans code : rien ne passe ici
        p.pin = Profiles.pinHash("p2", "1234")
        verify(Profiles.hasPin(p))
        verify(Profiles.checkPin(p, "1234"))
        verify(!Profiles.checkPin(p, "1235"))
        verify(Profiles.pinHash("p1", "1234") !== p.pin)          // lié au profil
        verify(Profiles.validPin("0042") && !Profiles.validPin("42") && !Profiles.validPin("12a4"))
    }
}
