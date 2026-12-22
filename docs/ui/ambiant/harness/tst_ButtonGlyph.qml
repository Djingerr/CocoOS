import QtQuick
import QtTest
import "../../../../app/gui/console"

// Les glyphes suivent la manette : lettres de la Xbox, lettres inversées de la
// Nintendo (Moonlight lit les boutons par position), symboles de la PlayStation.
TestCase {
    name: "ButtonGlyph"

    ButtonGlyph { id: a; label: "A" }
    ButtonGlyph { id: y; label: "Y" }
    ButtonGlyph { id: lr; label: "←→" }
    ButtonGlyph { id: menu; label: "≡" }
    ControllerLegend {
        id: legend
        hints: [ { glyph: "B", label: "b" }, { glyph: "Y", label: "y" }, { glyph: "R3", label: "r3" },
                 { glyph: "A", label: "a" }, { glyph: "←→", label: "lr" }, { glyph: "X", label: "x" } ]
    }

    function cleanup() { Theme.buttonLayout = "xbox" }

    function test_layouts() {
        compare([a.face, y.face], ["A", "Y"])
        Theme.buttonLayout = "nintendo"
        compare([a.face, y.face], ["B", "X"])
        Theme.buttonLayout = "playstation"
        compare([a.face, y.face], ["cross", "triangle"])
    }

    // Flèches et ≡ : absents de Sora, tracés (deux flèches : une pastille) ; le texte est caché.
    function test_drawnArrows() {
        compare(lr.arrows, [180, 0])
        verify(lr.width > lr.height)
        verify(menu.isMenu)
        compare(menu.width, menu.height)
        compare(a.arrows, null)
    }

    // Légendes : un seul ordre, quel que soit celui donné ; B en dernier, un glyphe inconnu juste avant.
    function test_legendOrder() {
        compare(legend.sorted.map(function(h) { return h.glyph }), ["←→", "A", "X", "Y", "R3", "B"])
    }
}
