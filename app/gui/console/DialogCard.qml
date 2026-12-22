import QtQuick

// La carte centrée de ConsoleDialog (`centered`), docs/design/micro/SPEC.md E1 : un rond accent, un
// titre, un message, des boutons pleins. Le choix en focus est clair et cerclé. Le premier choix porte
// le glyphe A, celui de `yKey` le glyphe Y. Aucune dépendance Moonlight.
Rectangle {
    id: card

    property var dialog
    property string icon: "mic"

    anchors.centerIn: parent
    width: Theme.dialogCardWidth
    height: column.height + Theme.dialogCardPadTop + Theme.dialogCardPadBottom + 2
    radius: Theme.radiusSheet           // celui de la feuille Options et du panneau latéral
    color: Theme.dialogCardFill
    border.width: 1
    border.color: Theme.dialogCardEdge
    opacity: dialog.reveal
    scale: Theme.reducedMotion ? 1 : Theme.dialogCardScale + (1 - Theme.dialogCardScale) * dialog.reveal

    MouseArea { anchors.fill: parent }   // un clic dans la carte ne la referme pas

    Column {
        id: column
        x: Theme.dialogCardPadSide + 1
        y: Theme.dialogCardPadTop + 1
        width: card.width - 2 * x

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.dialogCardDisc; height: width
            radius: width / 2
            color: Theme.accent
            Image {
                anchors.centerIn: parent
                source: "icons/" + card.icon + ".svg"
                width: Theme.dialogCardIcon; height: width
                sourceSize: Qt.size(width * Theme.scale, height * Theme.scale)
            }
        }
        Item { width: 1; height: Theme.dialogCardTitleTop }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: card.dialog.title
            color: Theme.ink
            font.family: Theme.fontUi; font.pixelSize: Theme.dialogCardTitleSize; font.weight: Font.DemiBold
            font.letterSpacing: Theme.dialogCardTitleSpacing
        }
        Item { width: 1; height: Theme.dialogCardMessageTop }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: card.dialog.message
            color: Theme.dialogCardMessageInk
            lineHeight: Theme.dialogCardMessageLine
            lineHeightMode: Text.FixedHeight
            font.family: Theme.fontUi; font.pixelSize: Theme.dialogCardMessageSize; font.weight: Font.Medium
        }
        Item { width: 1; height: Theme.dialogCardChoicesTop }
        Column {
            width: parent.width
            spacing: Theme.dialogCardChoiceGap
            Repeater {
                model: card.dialog.labels
                Pressable {
                    id: choice
                    required property int index
                    required property string modelData
                    readonly property bool focused: card.dialog.focusedButton === index
                    readonly property string glyph: {
                        var actions = card.dialog.actions
                        return actions[index] && actions[index].key === card.dialog.yKey ? "Y" : "A"
                    }
                    down: card.dialog.pressing && focused
                    downScale: Theme.pressRowScale
                    width: parent.width
                    height: Theme.dialogCardChoice
                    // L'anneau de focus, autour du bouton.
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -Theme.dialogCardRing
                        radius: height / 2
                        color: Theme.dialogCardRingFill
                        opacity: choice.focused ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.sheetFocusFade } }
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: height / 2
                        color: choice.focused ? Theme.ink : Theme.dialogCardChoiceFill
                        border.width: choice.focused ? 0 : 1
                        border.color: Theme.dialogCardEdge
                        Behavior on color { ColorAnimation { duration: Theme.sheetFocusFade } }
                    }
                    Row {
                        anchors.centerIn: parent
                        spacing: Theme.dialogCardGlyphGap
                        ButtonGlyph {
                            anchors.verticalCenter: parent.verticalCenter
                            label: choice.glyph
                            size: Theme.dialogCardGlyph
                            fontSize: Theme.dialogCardGlyphFont
                            weight: Font.Bold
                            ink: choice.focused ? Theme.background : Theme.ink
                            border.color: choice.focused ? Theme.dialogCardGlyphOnLight : Theme.dialogCardGlyphOnGlass
                            border.width: 1
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.verticalCenter: parent.verticalCenter
                            text: choice.modelData
                            color: choice.focused ? Theme.background : Theme.ink
                            font.family: Theme.fontUi; font.pixelSize: Theme.dialogCardChoiceSize; font.weight: Font.DemiBold
                        }
                    }
                    HoverArea {
                        anchors.fill: parent
                        onPointed: if (!card.dialog.pressing && !choice.focused) card.dialog.moveTo(choice.index)
                        onPressed: { card.dialog.focusedButton = choice.index; card.dialog.pressing = true }
                        onReleased: {
                            if (!card.dialog.pressing) return
                            card.dialog.pressing = false
                            if (containsMouse) card.dialog.activate()
                        }
                        onCanceled: card.dialog.pressing = false
                    }
                }
            }
        }
    }
}
