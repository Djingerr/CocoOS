import QtQuick

// Écran de message, à la place du héros et de l'étagère de l'accueil : recherche du
// PC, chargement des jeux, appairage. Même ancrage et même titre que le bloc héros
// (posé par le bas : un titre sur deux lignes le fait grandir vers le haut), puis
// une explication, un code éventuel en grandes cases et une ligne d'état ; la
// légende des boutons en bas à gauche.
// Présentation pure, en pixels du canevas : à poser dans HomeScreen.stage.
FocusScope {
    id: root

    property bool shown: false
    property string title
    property string text                 // explication, sous le titre ; vide = masquée
    property string code                 // chiffres en grandes cases ; vide = pas de code
    property int codeFocus: -1           // case en cours de saisie (soulignée), -1 = aucune
    property string status               // ligne d'état ; vide = masquée
    property bool error: false           // la ligne d'état signale un échec
    property bool busy: false            // attente en cours : un segment parcourt la piste
    property var hints: []               // légende : [{ glyph, label }]

    // A, au relâché (son entrée de la légende s'écrase pendant l'appui). Seul un appui
    // fait ici compte : le relâché d'un A qui a amené cet écran ne fait rien.
    signal activated()
    property bool pressing: false
    // À la souris : A de la légende → activated() ; ses autres boutons → hintTriggered(glyph).
    // Une case du code (codeFocus ≥ 0) : cliquée → cellClicked(i), molette → cellWheel(i, ±1).
    signal hintTriggered(string glyph)
    signal cellClicked(int index)
    signal cellWheel(int index, int steps)

    // Refus (code faux) : les cases du code se secouent.
    function refuse() { codeRow.refuse() }

    anchors.fill: parent
    Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) pressing = true }
    Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) pressing = true }
    Keys.onReleased: function(event) {
        if (pressing && !event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
            pressing = false
            activated()
        }
    }
    onActiveFocusChanged: if (!activeFocus) pressing = false
    visible: shown || appear.opacity > 0

    // L'écran qui sort s'efface vite ; celui qui entre attend qu'il soit parti.
    Appear {
        id: appear
        anchors.fill: parent
        shown: root.shown
        delay: Theme.messageSwap
        hideDuration: Theme.messageSwap

        Column {
            id: body
            x: Theme.margin
            y: Theme.heroBottom - height
            width: Theme.heroWidth

            Text {
                textFormat: Text.PlainText
                width: Theme.heroTitleWidth      // (plus large que le texte : « Chargement de vos jeux » sur une ligne)
                text: root.title
                color: Theme.ink
                wrapMode: Text.WordWrap
                maximumLineCount: Theme.heroTitleMaxLines
                elide: Text.ElideRight
                lineHeightMode: Text.FixedHeight
                lineHeight: Theme.heroTitleLineHeight
                font.family: Theme.fontUi; font.pixelSize: Theme.heroTitleSize; font.weight: Font.DemiBold
                font.letterSpacing: Theme.heroTitleSpacing
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                topPadding: Theme.messageTextTop
                visible: root.text !== ""
                text: root.text
                color: Theme.heroSubColor
                wrapMode: Text.WordWrap
                lineHeightMode: Text.FixedHeight
                lineHeight: Theme.heroSubHeight
                font.family: Theme.fontUi; font.pixelSize: Theme.heroSubSize
            }

            Pressable {
                id: codeRow
                visible: root.code !== ""
                width: cells.width; height: cells.height
                Row {
                    id: cells
                    topPadding: Theme.messageBlockTop
                    spacing: Theme.codeCellGap
                    Repeater {
                        model: root.code.length
                        Rectangle {
                            readonly property bool focused: index === root.codeFocus
                            width: Theme.codeCellSize.width; height: Theme.codeCellSize.height
                            radius: Theme.codeCellRadius
                            color: focused ? Theme.codeCellFocusFill
                                 : cellMouse.containsMouse ? Theme.codeCellHoverFill : Theme.codeCellFill
                            Behavior on color { ColorAnimation { duration: Theme.hoverFade } }
                            HoverArea {
                                id: cellMouse
                                anchors.fill: parent
                                enabled: root.codeFocus >= 0
                                onClicked: root.cellClicked(index)
                                onWheel: function(wheel) {
                                    if (wheel.angleDelta.y !== 0) root.cellWheel(index, wheel.angleDelta.y > 0 ? 1 : -1)
                                }
                            }
                            Text {
                                anchors.centerIn: parent
                                text: root.code.charAt(index)
                                color: root.codeFocus < 0 || parent.focused ? Theme.ink : Theme.ink2
                                font.family: Theme.fontUi; font.pixelSize: Theme.codeDigitSize; font.weight: Font.Medium
                            }
                            Rectangle {
                                visible: parent.focused
                                anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                                          margins: Theme.codeUnderlineInset }
                                height: Theme.underlineHeight; radius: Theme.underlineRadius
                                color: Theme.accent
                            }
                        }
                    }
                }
            }

            // Ligne d'état : elle apparaît en dépliant (sa place, puis le texte qui descend).
            Item {
                readonly property bool shown: root.status !== ""
                width: statusText.width
                height: shown ? statusText.implicitHeight : 0
                visible: height > 0
                clip: true
                Behavior on height {
                    NumberAnimation {
                        duration: Theme.unfoldDuration
                        easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveOut
                    }
                }
                Text {
                    id: statusText
                    textFormat: Text.PlainText
                    width: body.width           // une ligne longue passe à la ligne, elle ne déborde pas
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    topPadding: Theme.messageBlockTop
                    y: parent.shown ? 0 : -Theme.unfoldShift
                    opacity: parent.shown ? 1 : 0
                    text: root.status
                    color: root.error ? Theme.accent : Theme.ink2
                    font.family: Theme.fontUi; font.pixelSize: Theme.launchStageSize
                    Behavior on y {
                        NumberAnimation {
                            duration: Theme.unfoldMove
                            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveOut
                        }
                    }
                    Behavior on opacity {
                        NumberAnimation {
                            duration: Theme.unfoldFade
                            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveOut
                        }
                    }
                }
            }
            // La piste de l'écran de lancement, parcourue par un segment orange.
            Item {
                width: Theme.launchProgressWidth
                height: track.y + track.height
                visible: root.busy
                Rectangle {
                    id: track
                    y: root.status !== "" ? Theme.launchTrackTop : Theme.messageBlockTop
                    width: parent.width; height: Theme.launchTrackHeight
                    radius: height / 2
                    color: Theme.launchTrackColor
                    clip: true
                    Rectangle {
                        width: parent.width * Theme.waitBarSpan; height: parent.height
                        radius: parent.radius
                        color: Theme.accent
                        NumberAnimation on x {
                            from: -Theme.launchProgressWidth * Theme.waitBarSpan; to: Theme.launchProgressWidth
                            duration: Theme.waitBarSweep; easing.type: Easing.InOutCubic
                            loops: Animation.Infinite
                            running: root.busy && root.visible
                        }
                    }
                }
            }
        }

        ControllerLegend {
            x: Theme.margin
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.sheetPadBottom
            hints: root.hints
            pressing: root.pressing
            onTriggered: function(glyph) {
                if (glyph === "A") root.activated()
                else root.hintTriggered(glyph)
            }
        }
    }
}
