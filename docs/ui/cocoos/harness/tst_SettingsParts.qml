import QtQuick
import QtTest
import "../../../../app/gui/console"

// Pièces des Options et Réglages : feuille d'options (un clic sur l'onglet actif ne remet rien à
// zéro), vu-mètre du micro (la largeur de sa carte), indicateur de volume (la butée n'interrompt pas
// l'ouverture de la capsule).
//
//   QML_XHR_ALLOW_FILE_READ=1 QT_QPA_PLATFORM=offscreen qmltestrunner-qt6 -import ../../ambiant/harness/stubs -input tst_SettingsParts.qml
Item {
    width: 1280; height: 800

    OptionsSheet {
        id: sheet
        anchors.fill: parent
        tabs: [ { label: "Flux", rows: [ { key: "a", label: "A", options: ["1", "2"], index: 0, group: "g" },
                                         { key: "b", label: "B", options: ["1", "2"], index: 0, group: "g" } ] },
                { label: "Console", rows: [ { key: "c", label: "C", options: ["1", "2"], index: 0, group: "g" } ] } ]
    }
    QtObject { id: mic; property bool muted: false; property real levelDb: -13; property real peakDb: -90; property int levelState: 2 }
    VuMeter { id: meterFull; mic: mic; label: "Niveau"; width: 800; height: 100; y: 300 }
    VuMeter { id: meterNarrow; mic: mic; label: "Niveau"; width: 400; height: 100; y: 400 }
    VolumeHud { id: hud; level: 0.5 }

    TestCase {
        name: "SettingsParts"
        when: windowShown

        function init() { Sounds.enabled = false }

        function test_clickOnTheActiveTabKeepsTheFocusedRow() {
            sheet.open(0)
            sheet.forceActiveFocus()
            keyClick(Qt.Key_Down)
            compare(sheet.current, 1)
            sheet.switchTab(0)                       // le clic sur l'onglet déjà actif : dir = 0
            compare(sheet.tab, 0)
            compare(sheet.current, 1)
            sheet.switchTab(1)
            compare(sheet.tab, 1)
            sheet.close()
        }

        // La barre prend toute la largeur de sa carte (jusqu'au bord de la valeur et du curseur du
        // volume, en 16:9 aussi) : ses segments s'élargissent ou rétrécissent avec elle.
        function test_meterFitsItsCard() {
            compare(meterFull.scaleWidth, 800 - 2 * Theme.setMicPadH)
            compare(meterNarrow.scaleWidth, 400 - 2 * Theme.setMicPadH)
            verify(meterNarrow.segmentWidth > 0 && meterNarrow.segmentWidth < meterFull.segmentWidth)
            fuzzyCompare(Theme.micSegments * meterFull.segmentWidth + (Theme.micSegments - 1) * Theme.micSegmentGap,
                         meterFull.scaleWidth, 0.01)
        }

        // Appui en butée, capsule encore fine : elle s'ouvre en s'animant (pas d'un coup à 48).
        function test_pressAtTheLimitStillAnimatesTheExpansion() {
            Theme.reducedMotion = false
            hud.press(1, true)
            wait(60)
            verify(hud.height > Theme.hudThin)
            verify(hud.height < Theme.hudThick - Theme.hudBumpHeight - 2)   // loin du but : l'ouverture se joue
            tryCompare(hud, "height", Theme.hudThick, 2000)
        }
    }
}
