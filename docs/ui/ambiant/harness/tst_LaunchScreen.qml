import QtQuick
import QtTest
import "../../../../app/gui/console"

// LaunchScreen : un échec précoce se voit tout de suite, un écran qui se ferme n'obéit plus à la
// manette, et « Réduire les animations » raccourcit les fondus.
Item {
    width: 1280; height: 800

    LaunchScreen {
        id: launch
        anchors.fill: parent
        origin: Qt.rect(100, 100, 200, 300)
    }
    SignalSpy { id: cancelSpy; target: launch; signalName: "cancelRequested" }
    SignalSpy { id: retrySpy; target: launch; signalName: "retryRequested" }

    TestCase {
        name: "LaunchScreen"
        when: windowShown

        function init() {
            Sounds.enabled = false
            Theme.reducedMotion = false
            cancelSpy.clear(); retrySpy.clear()
            launch.cancellable = true
            launch.open()
        }
        function cleanup() { Theme.reducedMotion = false }

        // Échec pendant l'ouverture (avant les 800 ms de l'anneau) : la colonne apparaît aussitôt,
        // ses animations (secousse, « ! », boutons) jouent sous les yeux.
        function test_earlyFailureShowsTheColumn() {
            wait(50)
            verify(!launch.loaderShown)
            launch.errorTitle = "Échec"; launch.error = "Détail"
            verify(launch.loaderShown, "l'échec joue dans une colonne invisible")
        }

        // Rouvrir ne garde ni un A enfoncé, ni l'échec précédent.
        function test_openForgetsAHeldA() {
            launch.errorTitle = "Échec"; launch.error = "Détail"
            keyPress(Qt.Key_Return)
            verify(launch.aDown)
            launch.open()
            verify(!launch.aDown)
        }

        // Pendant le retour à la jaquette, B/A ne ré-émettent rien.
        function test_leavingIgnoresTheGamepad() {
            launch.errorTitle = "Échec"; launch.error = "Détail"
            launch.close(true)
            verify(launch.leaving)
            keyClick(Qt.Key_Escape)
            keyPress(Qt.Key_Return); keyRelease(Qt.Key_Return)
            compare(cancelSpy.count, 0)
            compare(retrySpy.count, 0)
        }

        // Sans « leaving », la même touche annule bien (le garde ne bloque pas tout).
        function test_escapeStillCancels() {
            keyClick(Qt.Key_Escape)
            compare(cancelSpy.count, 1)
        }

        // Perdre le focus pendant l'appui de A ne laisse pas le bouton enfoncé.
        function test_losingFocusReleasesA() {
            launch.errorTitle = "Échec"; launch.error = "Détail"
            keyPress(Qt.Key_Return)
            verify(launch.aDown)
            launch.focus = false
            launch.parent.forceActiveFocus()
            verify(!launch.aDown)
        }

        // Réduire les animations : l'image du jeu a fini de remplacer la jaquette en 250 + 200 ms
        // (au lieu de 250 + 800).
        function test_reducedMotionShortensTheArtFade() {
            Theme.reducedMotion = true
            launch.open()
            wait(Theme.launchArtDelay + 300)
            compare(launch.art, 1)
        }
    }
}
