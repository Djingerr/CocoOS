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

    // Un seul ordre sur tous les écrans, quel que soit celui de `hints` : directions et gâchettes,
    // A, X, Y, LT, ≡, puis B, toujours en dernier, à droite. Un glyphe absent de la liste se range
    // avant B ; à rang égal, l'ordre donné est gardé.
    readonly property var order: ["↕", "↔", "←→", "LB", "RB", "LB RB", "A", "X", "Y", "LT", "≡"]
    function rank(glyph) {
        var r = order.indexOf(glyph)
        return glyph === "B" ? order.length + 1 : r < 0 ? order.length : r
    }
    readonly property var sorted: hints.map(function(h, i) { return { h: h, i: i } })
        .sort(function(p, q) { return rank(p.h.glyph) - rank(q.h.glyph) || p.i - q.i })
        .map(function(p) { return p.h })

    spacing: Theme.legendGap

    // Fabriquée la première fois qu'elle se montre : l'accueil porte une quarantaine de légendes d'écrans fermés.
    // `built: true` quand une liste se mesure sur elle : sinon la liste changerait de hauteur en s'ouvrant.
    property bool built: false
    onVisibleChanged: if (visible) built = true
    Component.onCompleted: if (visible) built = true

    Repeater {
        model: root.built ? root.sorted : []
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
