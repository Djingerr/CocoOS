import QtQuick
import QtQuick.Effects
import ".."

// Bibliothèque de la première configuration (SetupBibliotheque) : à gauche les jaquettes qui
// arrivent (18 places, les autres en attente, qui scintillent) et la progression « 132 / 214 » ;
// à droite les préférences (une SettingsList, `rows`) et « ≡ Commencer ». Les préférences
// prennent la manette ; Start (≡) ou un clic sur le bouton : `started`. Sur le canevas ;
// aucune dépendance Moonlight.
FocusScope {
    id: root

    property var covers: []              // images des premières jaquettes (url)
    property var dimmed: []              // jaquette par jaquette : jeu pas encore téléchargé (grisé)
    property int done: 0                 // jaquettes et informations reçues…
    property int total: 0                // …sur tant
    property alias rows: prefs.rows
    property alias list: prefs
    property bool pressing: false        // ≡ enfoncé : le bouton s'écrase
    property bool active: true           // faux quand le contenu est fondu (fin de config)

    signal changed(string key, int index)
    signal action(string key)            // une ligne d'action des préférences (micro, images…)
    signal started()

    // Mise en page fidèle à 1280 px de large ; en 4:3, marges, gouttière, grille et préférences
    // se resserrent ensemble pour tenir dans la largeur sans déborder à droite.
    readonly property real naturalGridWidth: Theme.libColumns * Theme.libTile.width + (Theme.libColumns - 1) * Theme.libTileGapX
    readonly property real naturalWidth: Theme.libPrefsLeft + Theme.libPrefsWidth + Theme.libGridLeft
    readonly property real overflow: Math.max(0, naturalWidth - width)
    // Plus large (16:9) : la même mise en page, centrée.
    readonly property real centering: Math.max(0, (width - naturalWidth) / 2)
    readonly property real sideMargin: overflow > 0 ? Math.max(Theme.marginStatus, Theme.libGridLeft - overflow * 0.2) : Theme.libGridLeft + centering
    readonly property real naturalGap: Theme.libPrefsLeft - (Theme.libGridLeft + naturalGridWidth)
    readonly property real columnGap: overflow > 0 ? Math.max(Theme.libStartGap, naturalGap - overflow * 0.15) : naturalGap
    readonly property real available: Math.max(Theme.libPrefsWidth, width - 2 * sideMargin - columnGap)
    readonly property real tileScale: overflow > 0 ? Math.min(1, Math.round(available * naturalGridWidth / (naturalGridWidth + Theme.libPrefsWidth)) / naturalGridWidth) : 1
    readonly property real gridWidth: naturalGridWidth * tileScale
    readonly property real prefsX: overflow > 0 ? sideMargin + gridWidth + columnGap : Theme.libPrefsLeft + centering
    readonly property real prefsWidth: overflow > 0 ? Math.max(1, available - gridWidth) : Theme.libPrefsWidth

    // Les jaquettes.
    Item {
        x: root.sideMargin
        y: Theme.libGridTop
        Repeater {
            model: Theme.libTiles
            Item {
                id: tile
                required property int index
                readonly property url art: root.covers[index] || ""
                readonly property bool dim: root.dimmed[index] === true
                x: (index % Theme.libColumns) * (Theme.libTile.width + Theme.libTileGapX) * root.tileScale
                y: Math.floor(index / Theme.libColumns) * (Theme.libTile.height + Theme.libTileGapY) * root.tileScale
                width: Theme.libTile.width * root.tileScale; height: Theme.libTile.height * root.tileScale
                // En attente : une plaque, qu'un reflet balaie.
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.libTileRadius
                    color: Theme.libSkeleton
                    clip: true
                    opacity: 1 - image.opacity
                    Rectangle {
                        id: shine
                        readonly property bool shimmers: root.active && tile.visible && image.status !== Image.Ready
                                                       && image.status !== Image.Error && !Theme.reducedMotion
                        visible: image.status !== Image.Ready && image.status !== Image.Error
                        width: parent.width / 2; height: parent.height
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: "transparent" }
                            GradientStop { position: 0.5; color: Theme.libShimmer }
                            GradientStop { position: 1; color: "transparent" }
                        }
                        SequentialAnimation on x {
                            running: shine.shimmers
                            loops: Animation.Infinite
                            PauseAnimation { duration: (tile.index % Theme.libColumns) * Theme.libShimmerStagger }
                            NumberAnimation {
                                from: -1.2 * shine.width; to: tile.width + 0.2 * shine.width
                                duration: Theme.libShimmerSweep; easing.type: Easing.InOutQuad
                            }
                        }
                    }
                }
                Image {
                    id: image
                    anchors.fill: parent
                    source: tile.art
                    fillMode: Image.PreserveAspectCrop
                    sourceSize: Qt.size(width * Theme.scale * 2, height * Theme.scale * 2)
                    asynchronous: true
                    opacity: status === Image.Ready ? (tile.dim ? Theme.libDimmedOpacity : 1) : 0
                    Behavior on opacity { NumberAnimation { duration: Theme.libTileFade } }
                    layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
                    layer.smooth: true
                    layer.textureSize: Qt.size(Math.max(1, Math.ceil(width * Theme.scale * Math.max(1, Screen.devicePixelRatio))),
                                               Math.max(1, Math.ceil(height * Theme.scale * Math.max(1, Screen.devicePixelRatio))))
                    layer.effect: MultiEffect { maskEnabled: true; maskSource: mask; saturation: tile.dim ? -1 : 0 }
                }
                Rectangle {
                    id: mask
                    anchors.fill: parent
                    radius: Theme.libTileRadius
                    visible: false
                    layer.enabled: true
                    layer.smooth: true
                    layer.textureSize: Qt.size(Math.max(1, Math.ceil(width * Theme.scale * Math.max(1, Screen.devicePixelRatio))),
                                               Math.max(1, Math.ceil(height * Theme.scale * Math.max(1, Screen.devicePixelRatio))))
                }
            }
        }
    }

    // La progression.
    Column {
        x: root.sideMargin
        y: Theme.libProgressTop
        width: Math.min(Theme.libProgressWidth, root.gridWidth)
        spacing: Theme.libBarGap
        visible: root.total > 0
        Item {
            width: parent.width; height: label.height
            Text {
                id: label
                text: qsTr("Jaquettes et informations")
                color: Theme.ink2
                font.family: Theme.fontUi; font.pixelSize: Theme.libProgressSize; font.weight: Font.Medium
            }
            Text {
                anchors.right: parent.right
                text: qsTr("%1 / %2").arg(root.done).arg(root.total)
                color: Theme.ink2
                font.family: Theme.fontUi; font.pixelSize: Theme.libProgressSize; font.weight: Font.Medium
                font.features: { "tnum": 1 }
            }
        }
        Rectangle {
            width: parent.width; height: Theme.libBar; radius: height / 2
            color: Theme.libBarTrack
            Rectangle {
                height: parent.height; radius: parent.radius
                width: parent.width * (root.total > 0 ? Math.min(1, root.done / root.total) : 0)
                color: Theme.accent
                Behavior on width { NumberAnimation { duration: Theme.libBarMove; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain } }
            }
        }
    }

    // Les préférences, et Commencer.
    SettingsList {
        id: prefs
        x: root.prefsX
        y: Theme.libGridTop
        // Trop de lignes pour l'écran : la liste défile, « Commencer » et la légende restent visibles.
        width: root.prefsWidth
        height: Math.min(contentHeight, root.height - Theme.libGridTop - Theme.libStartGap - start.height - Theme.libPrefsBottom)
        metrics: Theme.listSettings
        built: visible
        focus: true
        onChanged: function(key, index) { root.changed(key, index) }
        onActionRequested: function(key) { root.action(key) }
    }
    PillButton {
        id: start
        x: root.prefsX + root.prefsWidth - width
        y: Theme.libGridTop + prefs.height + Theme.libStartGap
        primary: true
        glyph: "≡"
        label: qsTr("Commencer")
        held: root.pressing
        onClicked: root.started()
    }
}
