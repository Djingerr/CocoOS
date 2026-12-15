import QtQuick
import QtTest
import "../../../../app/gui/console"

// Thème clair : `light` inverse l'encre, le fond et les voiles ; sombre (défaut), les valeurs d'origine.
TestCase {
    name: "Theme"

    function cleanup() { Theme.light = false }

    function lum(c) { return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b }

    function test_darkIsDefault() {
        compare(Theme.light, false)
        compare(String(Theme.background), "#000000")
        compare(String(Theme.ink), "#f5f5f7")
        compare(String(Theme.inkOnLight), "#000000")
        compare(Theme.wash(0.08), Qt.rgba(1, 1, 1, 0.08))
        compare(Theme.inkA(0.6), Qt.rgba(245 / 255, 245 / 255, 247 / 255, 0.6))
        compare(Theme.surf(30, 0.82), Qt.rgba(30 / 255, 30 / 255, 32 / 255, 0.82))
    }

    function test_lightInverts() {
        Theme.light = true
        verify(lum(Theme.background) > 0.9)
        verify(lum(Theme.ink) < 0.2)
        verify(lum(Theme.inkOnLight) > 0.9)          // texte sur une pastille d'encre : clair
        verify(lum(Theme.ink2) < 0.2)                // l'encre translucide reste de l'encre
        verify(lum(Theme.glassSheet) > 0.9)          // feuilles : blanches
        compare(Theme.wash(0.1).r, 0)                // les voiles assombrissent
        compare(Theme.scrim(0.5).r, Theme.background.r)
        compare(Theme.hairline.a > 0, true)
    }

    function test_whiteAccentBecomesInkInLight() {
        compare(Theme.accentColor(Theme.accentChoices[1]), Theme.accentChoices[1])
        Theme.light = true
        compare(Theme.accentColor(Theme.accentChoices[1]), "#1C1C1E")
        compare(Theme.accentColor(Theme.accentChoices[0]), Theme.accentChoices[0])   // l'orange ne change pas
        compare(Theme.accentSwatches.length, Theme.accentChoices.length)
    }

    function test_textOnAccentStaysReadable() {
        Theme.accent = Theme.accentChoices[0]
        wait(Theme.accentShift + 200)
        verify(lum(Theme.inkOnAccent) < 0.2)         // orange : texte sombre
        Theme.accent = "#1C1C1E"
        wait(Theme.accentShift + 200)
        verify(lum(Theme.inkOnAccent) > 0.9)         // accent sombre : texte clair
        Theme.accent = Theme.brand
        wait(Theme.accentShift + 200)
    }
}
