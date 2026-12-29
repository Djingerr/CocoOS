import QtQuick
import QtQuick.Shapes

// Glyphe d'un bouton de manette (A, B, Y…) : une lettre dans un rond. Cerclé par
// défaut ; plein dès qu'on lui donne une couleur de fond (`color`).
// `label` est le bouton par sa POSITION, comme Moonlight le lit (A en bas, B à
// droite, X à gauche, Y en haut) ; le glyphe suit la manette (Theme.buttonLayout) :
// lettres inversées sur une Nintendo, symboles sur une PlayStation. Les gâchettes
// (LB, RB) sont des pastilles : LB / RB, L1 / R1 ou L / R.
Rectangle {
    id: root

    property string label
    property color ink: Theme.ink            // lettre et contour
    property real fontSize: Theme.glyphFontSize
    property real size: Theme.glyphSize      // diamètre (hauteur d'une pastille)
    property int weight: Font.Medium

    readonly property var nintendo: ({ A: "B", B: "A", X: "Y", Y: "X", LB: "L", RB: "R" })
    readonly property var playstation: ({ A: "cross", B: "circle", X: "square", Y: "triangle", LB: "L1", RB: "R1" })
    // Ce qui est dessiné : une lettre, ou "cross" / "circle" / "square" / "triangle".
    // (deux gâchettes dans une pastille, « LB RB » : chacune suit la manette)
    readonly property string face: label.split(" ").map(function(part) {
        return Theme.buttonLayout === "nintendo" ? (nintendo[part] || part)
             : Theme.buttonLayout === "playstation" ? (playstation[part] || part)
             : part
    }).join(" ")
    readonly property bool isSymbol: ["cross", "circle", "square", "triangle"].indexOf(face) >= 0
    readonly property real symbol: height * Theme.glyphSymbolScale   // taille des symboles PlayStation
    // Flèches et menu (≡) : absents de Sora (une police de repli les dessinait, ou un carré vide),
    // ils sont tracés comme les flèches de l'aide de l'accueil. Angles de chaque flèche (0 : →) ;
    // deux flèches : une pastille.
    readonly property var arrowAngles: ({ "→": [0], "←": [180], "↑": [-90], "↓": [90],
                                          "←→": [180, 0], "◀▶": [180, 0], "↔": [180, 0], "↕": [-90, 90] })
    readonly property var arrows: arrowAngles[face] || null
    readonly property bool isMenu: face === "≡"
    readonly property real arrow: height * Theme.glyphArrowScale      // côté d'une flèche tracée

    // Deux lettres (LB, L1…) ou deux flèches : une pastille plus large que haute.
    width: arrows ? (arrows.length > 1 ? size * Theme.glyphPillScale : size)
         : face.length > 1 && !isSymbol && !isMenu ? Math.max(size * Theme.glyphPillScale, faceText.implicitWidth + 2 * Theme.glyphPillPad) : size
    height: size
    radius: height / 2
    color: "transparent"
    border.width: color.a > 0 ? 0 : Theme.glyphBorder
    border.pixelAligned: false   // garde le trait de 1,5 px (sinon arrondi à 2)
    border.color: ink

    Text {
        id: faceText
        anchors.centerIn: parent
        visible: !root.isSymbol && !root.arrows && !root.isMenu
        text: root.face
        color: root.ink
        font.family: Theme.fontUi; font.pixelSize: root.fontSize; font.weight: root.weight
    }

    // --- Symboles PlayStation ---
    Repeater {
        model: root.face === "cross" ? [45, -45] : []
        Rectangle {
            anchors.centerIn: parent
            width: root.symbol * 1.15; height: Theme.glyphBorder
            radius: height / 2
            color: root.ink
            antialiasing: true
            rotation: modelData
        }
    }
    Rectangle {
        anchors.centerIn: parent
        visible: root.face === "circle" || root.face === "square"
        width: root.symbol * (root.face === "circle" ? 0.95 : 0.8); height: width
        radius: root.face === "circle" ? width / 2 : 1
        color: "transparent"
        border.width: Theme.glyphBorder
        border.pixelAligned: false
        border.color: root.ink
    }
    // (créé seulement s'il est dessiné, comme les barres du menu : il y a plus de cent glyphes)
    Loader {
        anchors.centerIn: parent
        active: root.face === "triangle"
        sourceComponent: Component {
            Shape {
                width: root.symbol; height: root.symbol * 0.88
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: root.ink
                    strokeWidth: Theme.glyphBorder
                    fillColor: "transparent"
                    joinStyle: ShapePath.RoundJoin
                    startX: root.symbol / 2; startY: 0
                    PathLine { x: root.symbol; y: root.symbol * 0.88 }
                    PathLine { x: 0; y: root.symbol * 0.88 }
                    PathLine { x: root.symbol / 2; y: 0 }
                }
            }
        }
    }

    // --- Flèches (le tracé de HomeHelp, sur une grille de 12) et menu ---
    Row {
        anchors.centerIn: parent
        visible: root.arrows !== null
        Repeater {
            model: root.arrows || []
            Item {
                width: root.arrow; height: root.arrow
                Shape {
                    anchors.centerIn: parent
                    width: 12; height: 10
                    scale: root.arrow / 12
                    rotation: modelData
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: root.ink
                        strokeWidth: Theme.glyphBorder * 12 / Math.max(1, root.arrow)
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        PathSvg { path: "M7 1l4 4-4 4M11 5H1" }
                    }
                }
            }
        }
    }
    Column {
        anchors.centerIn: parent
        visible: root.isMenu
        spacing: root.arrow / 4
        Repeater {
            model: root.isMenu ? 3 : 0
            Rectangle { width: root.arrow; height: Theme.glyphBorder; radius: height / 2; color: root.ink; antialiasing: true }
        }
    }
}
