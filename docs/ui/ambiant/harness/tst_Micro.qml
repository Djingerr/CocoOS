import QtQuick
import QtTest
import "../../../../app/gui/console"

// Contrôles Micro sans périphérique, sans capture et sans réseau.
Item {
    width: 1280; height: 800

    QtObject {
        id: mic
        property bool muted: false
        property real levelDb: -14
        property real peakDb: -11
        property int levelState: 2
    }
    VuMeter { id: meter; width: 748; height: Theme.micRowHeight; mic: mic }
    SettingsList {
        id: list
        width: 748; height: 300
        rows: [{ key: "gain", label: "Volume du micro", slider: true, value: 70,
                 min: 0, max: 100, step: 5, stops: [], format: "%1 %", group: "mic" }]
        onChanged: function(key, value) {
            var row = Object.assign({}, rows[0])
            row.value = value
            rows = [row]
        }
    }
    ConsoleDialog {
        id: intro
        anchors.fill: parent
        centered: true
        title: "Votre micro est partagé"
        yKey: "settings"
        actions: [{ key: "ok", label: "Compris" }, { key: "settings", label: "Réglages du micro" }]
    }
    // Un menu latéral sans message, comme « Source » des Réglages › Micro.
    ConsoleDialog {
        id: sourceMenu
        anchors.fill: parent
        title: "Source"
        actions: [{ key: "0", label: "Automatique" }, { key: "1", label: "Micro de la console" }]
    }
    SignalSpy { id: chosen; target: intro; signalName: "chosen" }
    SignalSpy { id: closes; target: intro; signalName: "closed" }
    MicUiPreview { id: preview; anchors.fill: parent; renderer: function(state) { return "" } }

    TestCase {
        name: "Micro"
        function find(item, property) {
            for (var i = 0; i < item.children.length; i++) {
                var child = item.children[i]
                if (child[property] !== undefined) return child
                var found = find(child, property)
                if (found) return found
            }
            return null
        }
        when: windowShown

        function init() {
            Sounds.enabled = false
            mic.muted = false
            mic.levelDb = -14
            mic.peakDb = -11
            mic.levelState = 2
            intro.close()
            preview.close()
            chosen.clear()
            closes.clear()
        }

        function test_levelStates_data() {
            return [
                { tag: "silence", state: 0, db: -90, label: "Silence", value: "—" },
                { tag: "low", state: 1, db: -34, label: "Trop faible", value: "−34 dB" },
                { tag: "good", state: 2, db: -14, label: "Bon niveau", value: "−14 dB" },
                { tag: "loud", state: 3, db: -6, label: "Fort", value: "−6 dB" },
                { tag: "clipping", state: 4, db: -1.5, label: "Trop fort · baissez le volume", value: "−1 dB" }
            ]
        }
        function test_levelStates(data) {
            mic.levelState = data.state
            mic.levelDb = data.db
            compare(meter.stateLabel, data.label)
            compare(meter.dbLabel, data.value)
            mic.muted = true
            compare(meter.stateLabel, "Micro coupé")
            compare(meter.dbLabel, "—")
            compare(meter.lit, 0)
        }

        function test_gainFivePercentStepsAndBounds() {
            list.forceActiveFocus()
            list.reset()
            list.rows = [Object.assign({}, list.rows[0], {value: 70})]
            keyClick(Qt.Key_Right)
            compare(list.rows[0].value, 75)
            keyClick(Qt.Key_Left)
            compare(list.rows[0].value, 70)
            for (var i = 0; i < 21; i++) keyClick(Qt.Key_Right)
            compare(list.rows[0].value, 100)
            for (i = 0; i < 21; i++) keyClick(Qt.Key_Left)
            compare(list.rows[0].value, 0)
            // Souris : le même pas que la manette, jamais de compensation à l'appelant.
            list.dragTo(list.rows[0], 72, 100)
            compare(list.rows[0].value, 70)
            list.dragEnd()
        }

        // Y (et Start, indiscernable : Key_Hangup) ouvre les Réglages ; X (Key_Menu) n'est pas
        // le bouton annoncé par la légende et ne fait rien (défaut « X et Start déclenchent yKey »).
        function test_introY() {
            intro.open()
            verify(intro.activeFocus)
            keyClick(Qt.Key_Hangup)
            compare(chosen.count, 1)
            compare(chosen.signalArguments[0][0], "settings")
            compare(closes.count, 1)
            verify(!intro.opened)
        }
        function test_introXDoesNothing() {
            intro.open()
            keyClick(Qt.Key_Menu)
            compare(chosen.count, 0)
            compare(closes.count, 0)
            verify(intro.opened)
            intro.close()
        }
        function test_introAAndB() {
            intro.open()
            keyClick(Qt.Key_Return)
            compare(chosen.count, 1)
            compare(chosen.signalArguments[0][0], "ok")
            intro.open()
            keyClick(Qt.Key_Escape)
            compare(chosen.count, 1)  // B n'acquitte pas le premier usage.
            verify(!intro.opened)
        }
        function findText(item, text) {
            for (var i = 0; i < item.children.length; i++) {
                var child = item.children[i]
                if (child.text === text) return child
                var found = findText(child, text)
                if (found) return found
            }
            return null
        }
        // Panneau sans message (menu de l'accueil, téléchargement, Source) : les choix suivent le
        // titre, sans la ligne vide d'un Text vide.
        function test_dialogWithoutMessageHasNoBlankLine() {
            sourceMenu.open()
            var title = findText(sourceMenu, "Source")
            var label = findText(sourceMenu, "Automatique")
            verify(title && label)
            // (dans le repère du panneau : l'échelle de l'écran ne compte pas ; label.parent : le choix)
            var expected = title.y + title.height + Theme.dialogMessageTop + Theme.dialogChoicesTop
            fuzzyCompare(label.parent.mapToItem(title.parent, 0, 0).y, expected, 1)
            sourceMenu.close()
        }
        // E1 est une carte centrée : le panneau latéral reste caché, Y mène aux Réglages.
        function test_introCentredCard() {
            intro.open()
            var card = find(intro, "dialog")
            verify(card)
            compare(card.width, Theme.dialogCardWidth)
            tryCompare(card, "opacity", 1, 2000)
            compare(card.x + card.width / 2, intro.width / Theme.scale / 2)
            var before = chosen.count
            keyClick(Qt.Key_Hangup)
            compare(chosen.count, before + 1)
            compare(chosen.signalArguments[before][0], "settings")
            verify(!intro.opened)
        }
        // Manette : X (Key_Menu) ouvre le panneau, Y (Key_Hangup) change le niveau.
        function test_previewGamepadButtons() {
            preview.open()
            var level = preview.level
            keyClick(Qt.Key_Hangup)
            compare(preview.level, (level + 1) % 5)
            compare(preview.scene, 0)
            keyClick(Qt.Key_Menu)
            compare(preview.scene, 1)
            preview.close()
        }
        function test_previewTapHoldAndExit() {
            preview.muted = false
            preview.open()
            keyClick(Qt.Key_Return)
            verify(preview.muted)
            compare(preview.scene, 0)
            keyPress(Qt.Key_Return)
            tryCompare(preview, "scene", 1, Theme.micPreviewHold + 500)
            keyRelease(Qt.Key_Return)
            verify(preview.muted) // le relâché après appui long ne bascule pas
            keyClick(Qt.Key_Up) // en-tête
            keyClick(Qt.Key_Return)
            verify(!preview.muted)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down) // M'écouter (simulé)
            keyClick(Qt.Key_Return)
            verify(preview.listening)
            keyClick(Qt.Key_Escape)
            verify(!preview.listening)
            compare(preview.scene, 0)
            keyClick(Qt.Key_Escape)
            verify(!preview.opened)
        }
        // X depuis « Premier usage » : le dialogue se referme, le panneau a la main.
        function test_previewPanelClosesTheIntro() {
            preview.open()
            preview.moveScene(12)
            compare(preview.scene, 12)
            preview.panel()
            compare(preview.scene, 1)
            verify(preview.activeFocus)
            keyClick(Qt.Key_Down)
            compare(preview.row, 2)
            preview.close()
        }
        // La ligne du panneau (restée à 2 d'une visite précédente) ne bascule rien hors du panneau.
        function test_previewRowIsIgnoredOutsideThePanel() {
            preview.muted = false
            preview.open()
            preview.row = 2
            preview.moveScene(5)                 // casque branché
            keyClick(Qt.Key_Return)
            compare(preview.scene, 11)
            verify(!preview.listening)
            preview.close()
        }
        function test_previewAlertActionsAreSimulated() {
            preview.open()
            preview.moveScene(4) // voix détectée, A active fictivement
            keyClick(Qt.Key_Return)
            compare(preview.scene, 3)
            verify(!preview.muted)
            keyClick(Qt.Key_Return)
            compare(preview.scene, 2)
            verify(preview.muted)
            preview.moveScene(4) // PC indisponible, A rétablit fictivement
            compare(preview.scene, 6)
            keyClick(Qt.Key_Return)
            compare(preview.scene, 7)
            preview.close()
        }
    }
}
