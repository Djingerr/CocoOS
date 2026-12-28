pragma Singleton
import QtQuick
import ".."

// Jetons de l'écran de veille (docs/design/idle/tokens.json), en px de la grille de
// référence 1280 × 720. L'accent et la police viennent du thème de la console ; le reste est
// propre à la veille (son blanc #F5F5F7 n'est pas l'encre de l'accueil).
QtObject {
    readonly property size reference: Qt.size(1280, 720)
    // Échelle de la grille de référence à l'écran (posée par IdleScreen), puis rapport des pixels
    // logiques aux pixels de l'écran. Les couches (layer) et les SVG sont rendus à `textureScale`,
    // sinon la mise à l'échelle de la grille les agrandirait comme des images (texte pixellisé).
    // `Theme.scale` : la veille est posée sur le canevas de l'accueil, déjà mis à l'échelle de l'écran.
    property real scale: 1
    property real pixelRatio: 1
    readonly property real textureScale: scale * pixelRatio * Theme.scale

    // Couleurs. En thème clair, la veille le suit sans éblouir : un gris doux, plus sombre que
    // le fond de l'accueil, et l'encre sombre de l'accueil aux mêmes opacités ; les voiles et le
    // vignettage tirent vers ce gris au lieu du noir.
    readonly property bool light: Theme.light
    readonly property color background: light ? "#CDCDD3" : "#000000"
    readonly property color accent: Theme.accent
    readonly property color ink: light ? "#1C1C1E" : "#F5F5F7"
    function wash(a) { return light ? Qt.rgba(0, 0, 0, a) : Qt.rgba(1, 1, 1, a) }
    readonly property color textPrimary: ink
    readonly property color textStatus: Qt.alpha(ink, 0.78)
    readonly property color textSecondary: Qt.alpha(ink, 0.55)
    readonly property color textUnit: Qt.alpha(ink, 0.50)
    readonly property color textHint: Qt.alpha(ink, 0.50)
    readonly property color textTertiary: Qt.alpha(ink, 0.45)
    readonly property color textDate: Qt.alpha(ink, 0.60)   // date de l'écran 12
    readonly property color coverLabelInk: Qt.rgba(245 / 255, 245 / 255, 247 / 255, 0.45)   // posé sur la jaquette
    readonly property color keyHintStroke: Qt.alpha(ink, 0.45)
    readonly property color batteryStroke: Qt.alpha(ink, 0.45)
    readonly property color track: wash(0.12)
    readonly property color ringTrack: wash(0.16)
    readonly property color ringTrackRest: wash(0.14)
    readonly property color glassFill: wash(0.06)
    readonly property color glassStroke: wash(0.10)
    readonly property color hairline: wash(0.10)
    readonly property color coverRing: wash(0.07)
    readonly property color thumbRing: wash(0.10)
    readonly property color vignetteInner: Qt.rgba(0, 0, 0, 0.30)
    readonly property color vignetteOuter: Qt.rgba(0, 0, 0, 0.82)
    readonly property color clockGradientTop: light ? "#1C1C1E" : "#FFFFFF"
    readonly property color clockGradientBottom: light ? "#5A5A60" : "#A9A9AE"

    // Typographie : { size, weight, letterSpacing (px), lineHeight }
    readonly property string fontFamily: Theme.fontUi
    // Famille de la manette (Theme.buttonLayout : "xbox", "playstation", "nintendo").
    readonly property string buttonLayout: Theme.buttonLayout
    readonly property var eyebrow: ({ size: 12, weight: Font.DemiBold, letterSpacing: 0.96 })
    readonly property var title: ({ size: 68, weight: Font.DemiBold, letterSpacing: -3.06, lineHeight: 1.05 })
    readonly property var meta: ({ size: 17, weight: Font.Medium, letterSpacing: 0 })
    readonly property var bigNumber: ({ size: 72, weight: Font.DemiBold, letterSpacing: -3.24, lineHeight: 1.0 })
    readonly property var unit: ({ size: 28, weight: Font.Medium, letterSpacing: 0 })
    readonly property var caption: ({ size: 15, weight: Font.Medium, letterSpacing: 0 })
    readonly property var status: ({ size: 15, weight: Font.Medium, letterSpacing: 0 })
    readonly property var downloadRow: ({ size: 14, weight: Font.Medium, letterSpacing: 0 })
    readonly property var hint: ({ size: 14, weight: Font.Medium, letterSpacing: 0 })
    readonly property var keyGlyph: ({ size: 11, weight: Font.DemiBold, letterSpacing: 0 })
    readonly property var topClock: ({ size: 15, weight: Font.DemiBold, letterSpacing: 0 })
    readonly property var coverLabel: ({ size: 11, weight: Font.Medium, letterSpacing: 0.44 })
    readonly property var restDate: ({ size: 20, weight: Font.DemiBold, letterSpacing: 0 })
    readonly property var restClock: ({ size: 176, weight: Font.DemiBold, letterSpacing: -9.68, lineHeight: 1.0 })
    readonly property var capsuleTitle: ({ size: 15, weight: Font.DemiBold, letterSpacing: 0 })
    readonly property var capsuleSub: ({ size: 12, weight: Font.Medium, letterSpacing: 0 })
    // « 4G » / « 5G » à la place de l'icône Wi-Fi (pas de maquette : de la largeur de l'icône).
    readonly property var networkBadge: ({ size: 12, weight: Font.Bold, letterSpacing: 0 })
    readonly property var networkBadgeLarge: ({ size: 14, weight: Font.Bold, letterSpacing: 0 })

    // Rayons
    readonly property int radiusCover: 12
    readonly property int radiusCapsule: 38
    readonly property int radiusCoverThumb: 5
    readonly property int radiusKeyHint: 11
    readonly property int radiusLiveDot: 3

    // Effets
    readonly property real backdropBlurCssPx: 100
    readonly property real backdropSaturation: 1.1
    readonly property int backdropInset: -100
    readonly property real coverBrightnessPlaceholder: 0.62
    readonly property real coverBrightnessReal: 0.92     // à valider à l'œil sur l'appareil
    readonly property color coverLightFrom: Qt.rgba(1, 1, 1, 0.10)
    readonly property real coverLightStop: 0.42
    readonly property int reflectionGap: 6
    readonly property real reflectionStartAlpha: 0.22
    readonly property real reflectionFadeAt: 0.28
    readonly property real grainOpacity: 0.07
    readonly property var restGlow: ({ width: 1100, height: 520, centerX: 640, top: 470, stopAt: 0.65,
                                       blurCssPx: 120, opacity: 0.22 })

    // Mouvement
    readonly property var appleOut: [0.32, 0.72, 0, 1, 1, 1]       // Easing.Bezier
    readonly property var easeInOut: [0.42, 0, 0.58, 1, 1, 1]
    // Flou d'entrée (le poste le plus coûteux) : désactivable, opacité + translation gardent
    // l'essentiel de l'effet.
    // « Réduire les animations » : ni flou, ni montée, ni zoom de sortie ; des fondus de 200 ms.
    property bool entryBlur: !Theme.reducedMotion && !Theme.lite
    readonly property int entryShift: 18 * Theme.move
    readonly property real entryBlurCssPx: 8
    readonly property int entryDuration: 1000
    readonly property var entryDelays: ({
        cover: 0, eyebrow: 150, title: 220, meta: 290, bigBlock: 400, statusLine: 500,
        topRightClock: 600, downloadRow: 650, keyHint: 1000, restDate: 100, restClock: 200, restCapsule: 450
    })
    readonly property var entryDurations: ({ cover: 1200, restClock: 1200, restCapsule: 1100 })
    readonly property int driftPeriod: 90000
    readonly property var driftKeys: [[0, 0, 0], [0.33, 6, -4], [0.66, -5, 5], [1.0, 4, 6]]
    readonly property int backdropPanPeriod: 60000
    readonly property int coverTiltPeriod: 18000
    readonly property int perspective: 1400
    readonly property int coverSheenPeriod: 11000
    readonly property int liveDotPeriod: 2400
    readonly property int downloadArrowPeriod: 1800
    readonly property int barSheenPeriod: 2400
    readonly property int restGlowPeriod: 14000
    readonly property int batteryRingDelay: 600
    readonly property int batteryRingDuration: Theme.reducedMotion ? Theme.reducedSpring.duration : 1600
    readonly property int progressUpdate: 1000
    readonly property int stateCrossfade: Theme.reducedMotion ? Theme.reducedSpring.duration : 600
    readonly property int exitDuration: Theme.reducedMotion ? Theme.reducedSpring.duration : 320
    readonly property real exitScale: 1 + 0.02 * Theme.move
}
