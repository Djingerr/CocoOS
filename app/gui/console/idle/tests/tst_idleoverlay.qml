pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import ".."

// IdleOverlay : sortie de veille, puis ré-endormissement avant la fin du fondu de sortie
// (QML-2-01 / LOG-06) : la veille doit rester affichée et pouvoir se réveiller ensuite.
//
//   QT_QPA_PLATFORM=offscreen qmltestrunner-qt6 -input app/gui/console/idle/tests/tst_idleoverlay.qml
Item {
    id: window
    width: 1280; height: 720

    IdleStatusMock { id: mock; fixedNow: new Date(2026, 9, 27, 21, 46) }
    Component {
        id: overlayComponent
        IdleOverlay { anchors.fill: parent; status: mock }
    }

    TestCase {
        name: "IdleOverlay"
        when: windowShown

        function test_sleepWakeCycle() {
            var o = createTemporaryObject(overlayComponent, window)
            o.sleep()
            tryVerify(function() { return o.covering })
            o.wake()
            verify(!o.asleep)
            tryVerify(function() { return !o.visible }, 1500)
            o.sleep()
            tryVerify(function() { return o.covering })
        }

        function test_sleepDuringExitKeepsSleeping() {
            var o = createTemporaryObject(overlayComponent, window)
            o.sleep()
            tryVerify(function() { return o.covering })
            o.wake()
            wait(100)                                          // en pleine sortie (320 ms)
            o.sleep()
            verify(o.asleep)
            wait(600)                                          // la sortie interrompue ne doit rien fermer
            verify(o.asleep)
            verify(o.visible)
            tryVerify(function() { return o.covering })
            o.wake()                                           // et la veille se réveille encore
            verify(!o.asleep)
            tryVerify(function() { return !o.visible }, 1500)
        }
    }
}
