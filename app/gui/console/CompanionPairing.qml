import QtQuick

// Saisie du code d'appairage Companion à 6 chiffres, sur un écran de message.
// ⚠️ Sens INVERSE de l'appairage Moonlight (ConsoleHome, `pinScreen`) : ici le HOST
// affiche le code (notification du HostCompanion) et l'utilisateur le SAISIT sur la
// console (décision 2026-06-28).
// 100 % navigable manette : ←/→ change de case, ↑/↓ change le chiffre, A valide.
// Le clavier 0-9 / Retour arrière marche aussi (confort dev).
// Aucune dépendance Moonlight — piloté par ConsoleHome (`busy` : vérification en cours).
MessageScreen {
    id: root

    property string hostName: ""
    property string errorText: ""
    property string backLabel: qsTr("Plus tard")

    signal submitted(string code)
    signal cancelled()                      // B : plus tard (l'accueil reprend la main)

    // 6 chiffres, case active soulignée.
    property var digits: [0, 0, 0, 0, 0, 0]
    property int active: 0

    title: qsTr("Liaison avec %1").arg(hostName !== "" ? hostName : qsTr("votre PC"))
    text: qsTr("Saisissez le code à 6 chiffres affiché sur votre PC.")
    code: digits.join("")
    codeFocus: busy ? -1 : active
    status: errorText !== "" ? errorText : busy ? qsTr("Vérification…") : ""
    error: errorText !== ""
    hints: [ { glyph: "↕", label: qsTr("Chiffre") },
             { glyph: "↔", label: qsTr("Case") },
             { glyph: "A", label: qsTr("Valider") },
             { glyph: "B", label: backLabel } ]

    function reset() {
        digits = [0, 0, 0, 0, 0, 0]
        active = 0
        errorText = ""
        busy = false
    }

    function setDigit(i, v) {
        var d = digits.slice()
        d[i] = ((v % 10) + 10) % 10
        digits = d
    }

    function moveTo(i) {
        if (i < 0 || i > 5) {
            Sounds.play("edge")
            return
        }
        active = i
        Sounds.play("move")
    }

    function submit() {
        if (busy) return
        busy = true
        errorText = ""                      // (le même refus deux fois de suite se redit)
        Sounds.play("select")
        root.submitted(code)
    }

    // Pendant la vérification (busy), la saisie est gelée : le code envoyé ne bouge plus.
    Keys.onLeftPressed: if (!busy) moveTo(active - 1)
    Keys.onRightPressed: if (!busy) moveTo(active + 1)
    Keys.onUpPressed: if (!busy) { setDigit(active, digits[active] + 1); Sounds.play("tick") }
    Keys.onDownPressed: if (!busy) { setDigit(active, digits[active] - 1); Sounds.play("tick") }
    onActivated: submit()
    Keys.onEscapePressed: cancelled()
    onHintTriggered: function(glyph) { if (glyph === "B") cancelled() }
    // À la souris : cliquer une case la choisit, la molette y fait tourner le chiffre.
    onCellClicked: function(index) { if (index !== active) moveTo(index) }
    onCellWheel: function(index, steps) {
        active = index
        setDigit(index, digits[index] + steps)
        Sounds.play("tick")
    }
    // Code refusé par le PC : les cases se secouent, le message se déplie.
    onErrorTextChanged: if (errorText !== "") { refuse(); Sounds.play("deny") }
    Keys.onPressed: function(event) {
        if (busy && (event.key === Qt.Key_Backspace || (event.key >= Qt.Key_0 && event.key <= Qt.Key_9))) {
            event.accepted = true              // gelé, mais la touche ne traverse pas
        } else if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9) {
            setDigit(active, event.key - Qt.Key_0)
            if (active < 5) active = active + 1
            event.accepted = true
        } else if (event.key === Qt.Key_Backspace) {
            active = Math.max(0, active - 1)
            event.accepted = true
        }
    }
}
