import QtQuick
import QtTest
import "../../../../app/gui/console"

// Le relais d'alimentation (LAN Panel sur un Raspberry Pi) : l'adresse saisie, les demandes envoyées, ses réponses.
//   qmltestrunner-qt6 -input tst_PowerRelay.qml
Item {
    PowerRelay { id: relay; address: "dietpi"; machine: "PC du salon" }

    TestCase {
        name: "PowerRelay"

        function test_address() {
            compare(relay.clean(" http://DietPi/ "), "dietpi")
            compare(relay.clean("192.168.1.5:8080"), "192.168.1.5:8080")
            compare(relay.clean("mon pi"), "")
            compare(relay.clean("dietpi/shutdown/PC"), "")
            compare(relay.clean("moi@dietpi"), "")
            compare(relay.clean(""), "")
        }

        function test_requestsAndAnswers() {
            var real = relay.send, sent = [], answer = [true, ""]
            relay.send = function(method, address, path, done) { sent.push(method + " " + address + path); done(answer[0], answer[1]) }
            relay.wake(function() {}); relay.shutdown(function() {})
            compare(sent, ["POST dietpi/wake/PC%20du%20salon", "POST dietpi/shutdown/PC%20du%20salon"])
            var got = 0
            var ask = function(ok, body) { answer = [ok, body]; relay.machines("dietpi", function(list) { got = list }) }
            ask(true, '{"machines":[{"name":"PC","status":"OFF"},{"name":"NAS","status":"ON"},{}]}')
            compare(got, [{ name: "PC", on: false }, { name: "NAS", on: true }])
            ask(true, "<!doctype html>")               // une autre page web à cette adresse
            compare(got, null)
            ask(false, '{"machines":[]}')
            compare(got, null)
            relay.send = real
        }

        // Rien n'écoute là : la réponse est « non », une seule fois.
        function test_nobodyAnswers() {
            var answers = []
            ignoreWarning(/Relais : GET/)
            relay.machines("127.0.0.1:9", function(list) { answers.push(list) })
            tryCompare(answers, "length", 1, 5000)
            compare(answers[0], null)
            verify(!relay.guard.running)
        }

        // Une demande abandonnée avant toute réponse (relais muet, ou demande suivante) répond « non » aussi.
        function test_abandonedRequestAnswersNo() {
            var answers = []
            ignoreWarning(/pas de réponse/)
            relay.machines("127.0.0.1:9", function(list) { answers.push(list) })
            relay.abandon()                             // (ce que fait le délai de garde)
            compare(answers, [null])
            wait(200)
            compare(answers.length, 1)
        }
    }
}
