pragma Singleton
import QtQuick

// Faux ComputerManager : ConsoleHome le passe aux modèles et écoute la fin d'un
// « quitter le jeu » ; la première configuration y ajoute un PC par son adresse.
QtObject {
    signal quitAppCompleted(var error)
    signal computerAddCompleted(var success, var detectedPortBlocking)
    property var added: []              // adresses demandées (tests)
    // Liste des hôtes connus (getComputers(), triée par nom) : les lignes du faux ComputerModel,
    // qui s'inscrit ici, plus `lingering`, les hôtes déjà retirés du modèle que le fil de
    // travail (DeferredHostDeletionTask) n'a pas encore retirés de m_KnownHosts.
    property var hostModel: null
    property var lingering: []
    function knownNames() {
        var names = lingering.slice()
        for (var i = 0; hostModel && i < hostModel.count; i++)
            if (names.indexOf(hostModel.get(i).name) < 0) names.push(hostModel.get(i).name)
        return names.sort(function(a, b) { return a.toLowerCase() < b.toLowerCase() ? -1 : a.toLowerCase() > b.toLowerCase() ? 1 : 0 })
    }
    function addNewHostManually(address) { added = added.concat([address]) }
    function startPolling() {}
}
