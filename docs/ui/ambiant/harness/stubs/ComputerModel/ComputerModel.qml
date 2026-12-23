import QtQuick

// Faux ComputerModel : un seul PC, en ligne, appairé et réveillable (adresse MAC
// connue). `wakes` compte les réveils demandés.
ListModel {
    property int wakes: 0
    signal pairingCompleted(var error)

    function initialize(manager) {
        append({ uuid: "uuid-Djinger", name: "Djinger", online: true, paired: true, statusUnknown: false, wakeable: true })
    }
    function generatePinString() { return "1234" }
    function pairComputer(index, pin) {}
    function deleteComputer(uuid) {
        for (var i = 0; i < count; i++)
            if (get(i).uuid === uuid) return remove(i)
    }
    function wakeComputer(index) { wakes++ }
}
