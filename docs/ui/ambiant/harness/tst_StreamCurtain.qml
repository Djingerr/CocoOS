import QtQuick
import QtTest
import "../../../../app/gui/console"

// StreamCurtain : le rideau entre un jeu et l'accueil reste jusqu'à la fin de son retour vers la
// jaquette, compte son affichage minimum depuis le retour (ou le message d'attente), et suit
// « Réduire les animations ».
Item {
    width: 1280; height: 800

    StreamCurtain {
        id: curtain
        anchors.fill: parent
    }

    TestCase {
        name: "StreamCurtain"
        when: windowShown

        function init() {
            Theme.reducedMotion = false
            curtain.origin = Qt.rect(100, 100, 200, 300)
            curtain.cover()
            curtain.reveal("")
        }
        function cleanup() { Theme.reducedMotion = false }

        // Le cadre rétrécit pendant 80 + 900 ms ; le fondu de la jaquette finit à 380 + 500 ms :
        // le rideau ne se cache qu'à la fin du plus long, pas à la fin du fondu.
        function test_staysUntilTheFrameArrives() {
            curtain.revealedAt = Date.now() - 5000
            curtain.dismiss()
            wait(Theme.returnArtDelay + Theme.returnThumbFade + 40)
            verify(curtain.active, "le rideau a disparu avant la fin du rétrécissement")
            tryVerify(function() { return !curtain.active }, 1500)
            compare(curtain.grow, 0)
        }

        // Le minimum d'affichage part du retour à l'accueil, pas de la connexion du flux
        // (une partie de plus de 700 ms ne doit pas lever le rideau aussitôt).
        function test_minimumShowCountsFromTheReturn() {
            curtain.revealedAt = Date.now() - 60000           // la partie dure depuis une minute
            curtain.reveal("Fermeture de Jeu…", true)           // la fenêtre revient, on attend le PC
            curtain.dismiss()
            verify(curtain.covering, "levé sans avoir laissé lire le message")
            tryVerify(function() { return !curtain.covering }, 2000)
        }

        // Avec « Réduire les animations », les fondus durent 200 ms : le rideau est parti bien
        // avant les 980 ms du mouvement normal.
        function test_reducedMotionShortensTheFades() {
            Theme.reducedMotion = true
            curtain.revealedAt = Date.now() - 5000
            curtain.dismiss()
            tryVerify(function() { return !curtain.active }, 700)
        }
    }
}
