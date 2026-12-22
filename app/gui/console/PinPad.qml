import QtQuick

// Le code à 4 chiffres d'un profil, à la manette : haut / bas changent le chiffre, gauche / droite
// passent de l'un à l'autre, A valide (`entered(code)`), B referme (`cancelled()`). `refuse()` :
// mauvais code (secousse). `forgettable` : Y, « Code oublié » (`forgotten()`), même pendant l'attente ;
// `notice` : une ligne sous les cases, jusqu'à la touche suivante. Modal, remplit son parent, comme WhoPlays.
FocusScope {
    id: root

    property string title: ""
    property string subtitle: ""
    property bool opened: false
    property var digits: [0, 0, 0, 0]
    property int active: 0
    // Trop de mauvais codes : aucun n'est accepté avant cette date (ms) ; le temps restant s'affiche.
    property double lockedUntil: 0
    property int waitSeconds: 0
    property bool forgettable: false
    property string notice: ""
    function tick() { waitSeconds = Math.max(0, Math.ceil((lockedUntil - Date.now()) / 1000)) }
    onLockedUntilChanged: tick()
    onOpenedChanged: tick()
    Timer { interval: 1000; repeat: true; running: root.opened && root.waitSeconds > 0; onTriggered: root.tick() }

    signal entered(string code)
    signal cancelled()
    signal forgotten()

    visible: opened
    function open(title, subtitle) {
        root.title = title
        root.subtitle = subtitle || ""
        notice = ""
        digits = [0, 0, 0, 0]
        active = 0
        opened = true
        forceActiveFocus()
        Sounds.play("open")
    }
    function close() {
        if (!opened) return
        opened = false
        Sounds.play("close")
    }
    function refuse() {
        digits = [0, 0, 0, 0]
        active = 0
        shake.restart()
        Sounds.play("deny")
    }
    function setDigit(v) {
        var d = digits.slice()
        d[active] = (v + 10) % 10
        digits = d
        Sounds.play("move")
    }

    Keys.onPressed: function(event) {
        event.accepted = true
        if (!opened || event.isAutoRepeat && event.key !== Qt.Key_Up && event.key !== Qt.Key_Down) return
        notice = ""
        if (forgettable && (event.key === Qt.Key_Hangup || event.key === Qt.Key_Y)) { root.forgotten(); return }
        if (waitSeconds > 0 && event.key !== Qt.Key_Escape) { Sounds.play("deny"); return }
        if (event.key === Qt.Key_Up) setDigit(digits[active] + 1)
        else if (event.key === Qt.Key_Down) setDigit(digits[active] - 1)
        else if (event.key === Qt.Key_Left) { if (active > 0) { active--; Sounds.play("move") } else Sounds.play("edge") }
        else if (event.key === Qt.Key_Right) { if (active < 3) { active++; Sounds.play("move") } else Sounds.play("edge") }
        else if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9) {     // (clavier : saisie directe)
            setDigit(event.key - Qt.Key_0)
            if (active < 3) active++
        }
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (active < 3) { active++; Sounds.play("move") }
            else { opened = false; Sounds.play("select"); root.entered(digits.join("")) }
        }
        else if (event.key === Qt.Key_Escape) { close(); root.cancelled() }
    }

    Rectangle { anchors.fill: parent; color: Theme.scrim(0.94) }
    MouseArea { anchors.fill: parent }

    Column {
        id: body
        anchors.centerIn: parent
        spacing: Theme.pinGap
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: root.title
            color: Theme.ink
            font.family: Theme.fontUi; font.pixelSize: Theme.whoTitleSize; font.weight: Font.DemiBold
            font.letterSpacing: -0.03 * Theme.whoTitleSize
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: text !== ""
            textFormat: Text.PlainText
            text: root.waitSeconds > 0
                  ? qsTr("Trop d’essais : réessayez dans %1").arg(Math.floor(root.waitSeconds / 60) + ":" + ("0" + root.waitSeconds % 60).slice(-2))
                  : root.subtitle
            color: Theme.ink2
            font.family: Theme.fontUi; font.pixelSize: Theme.setupTextSize; font.weight: Font.Medium
        }
        Row {
            id: boxes
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.pairBoxGap
            property real shift: 0
            transform: Translate { x: boxes.shift }
            SequentialAnimation {
                id: shake
                NumberAnimation { target: boxes; property: "shift"; to: 14; duration: 50 }
                NumberAnimation { target: boxes; property: "shift"; to: -14; duration: 80 }
                NumberAnimation { target: boxes; property: "shift"; to: 8; duration: 70 }
                NumberAnimation { target: boxes; property: "shift"; to: 0; duration: 60 }
            }
            Repeater {
                model: 4
                Rectangle {
                    required property int index
                    readonly property bool on: root.opened && root.active === index
                    width: Theme.pairBox; height: Theme.pairBox * 1.2
                    radius: Theme.pairBoxRadius
                    color: Theme.inkA(on ? 0.14 : 0.07)
                    border.width: on ? 2 : 1
                    border.color: on ? Theme.ink : Theme.inkA(0.2)
                    // Masqué, sauf le chiffre en cours de réglage.
                    Text {
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: parent.on ? String(root.digits[index]) : (index < root.active ? "•" : "")
                        color: Theme.ink
                        font.family: Theme.fontUi; font.pixelSize: Theme.pairDigitSize; font.weight: Font.DemiBold
                    }
                }
            }
        }
    }

    // (hors de la colonne : les cases ne bougent pas quand elle paraît)
    Text {
        anchors { top: body.bottom; topMargin: Theme.pinGap; horizontalCenter: parent.horizontalCenter }
        width: Theme.pinNoticeWidth
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        text: root.notice
        color: Theme.accent
        font.family: Theme.fontUi; font.pixelSize: Theme.setupTextSize; font.weight: Font.Medium
    }

    ControllerLegend {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.legendBottomCoco - height
        spacing: Theme.offlineLegendGap
        textSize: Theme.legendSizeCoco
        glyphGap: Theme.legendGlyphGapCoco
        hints: [ { glyph: "↕", label: qsTr("Chiffre") }, { glyph: "A", label: root.active < 3 ? qsTr("Suivant") : qsTr("Valider") },
                 { glyph: "B", label: qsTr("Annuler") } ]
               .concat(root.forgettable ? [ { glyph: "Y", label: qsTr("Code oublié") } ] : [])
    }
}
