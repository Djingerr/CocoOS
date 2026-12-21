import QtQuick

// Légende des boutons de la manette : un glyphe, puis ce qu'il fait.
// hints : [{ glyph: "B", label: "Fermer" }, …]. À la souris, une entrée de bouton
// (A, B, X, Y) s'éclaire au survol et, cliquée, émet triggered(glyph) : à l'appelant
// d'y faire ce que fait le bouton. Aucune dépendance Moonlight.
Row {
    id: root

    property var hints: []
    property bool pressing: false        // A enfoncé : son entrée s'écrase (Pressable)
    property int textSize: Theme.legendSize
    property int glyphGap: Theme.legendGlyphGap
    signal triggered(string glyph)

    spacing: Theme.legendGap

    Repeater {
        model: root.hints
        Pressable {
            id: entry
            readonly property bool clickable: ["A", "B", "X", "Y"].indexOf(modelData.glyph) >= 0
            // Seul le survol s'anime : au changement de thème, l'encre change d'un coup avec le reste
            // (une ColorAnimation la faisait passer de blanc à noir sur le fond clair, elle papillotait).
            property real hover: area.containsMouse && clickable ? 1 : 0
            Behavior on hover { NumberAnimation { duration: Theme.hoverFade } }
            readonly property color ink: Qt.tint(Theme.ink2, Qt.rgba(Theme.ink.r, Theme.ink.g, Theme.ink.b, hover))
            width: hint.width; height: hint.height
            down: root.pressing && modelData.glyph === "A" || area.pressed
            Row {
                id: hint
                spacing: root.glyphGap
                ButtonGlyph {
                    label: modelData.glyph; ink: entry.ink
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.label
                    color: entry.ink
                    font.family: Theme.fontUi; font.pixelSize: root.textSize; font.weight: Font.Medium
                }
            }
            HoverArea {
                id: area
                anchors.fill: parent
                enabled: entry.clickable
                onClicked: root.triggered(modelData.glyph)
            }
        }
    }
}
