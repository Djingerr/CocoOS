import QtQuick
import QtQuick.Effects

// Choix de la jaquette ou du fond d'un jeu (« Gérer le jeu » de la fiche, demande de Coco) :
// les images que propose le PC (la sienne par défaut, celle de Playnite, celles du Steam Store),
// en aperçus côte à côte, l'actuelle marquée. ← / → choisissent, A garde, B revient sans rien
// changer. Présentation pure, sur le canevas : l'appelant fournit les aperçus (`previews`, une
// URL par image, vide tant qu'elle arrive) et reçoit `chosen(index)`.
FocusScope {
    id: root

    property string gameName
    property string kind: "cover"        // cover (3:4, le carrousel) ou bg (16:9, derrière le jeu)
    property var previews: []            // une URL locale par image proposée ; "" : en chargement
    property int current: 0              // l'image servie aujourd'hui
    property int index: 0
    property bool busy: false            // le choix part au PC

    signal chosen(int index)
    signal closed()

    property bool opened: false
    readonly property bool cover: kind === "cover"
    readonly property real itemWidth: cover ? Theme.artPickCoverHeight * 3 / 4 : Theme.artPickBgWidth
    readonly property real itemHeight: cover ? Theme.artPickCoverHeight : Theme.artPickBgWidth * 9 / 16

    function open(name, what, count, now) {
        gameName = name
        kind = what
        var list = []
        for (var i = 0; i < count; i++) list.push("")
        previews = list
        current = index = now
        busy = false
        opened = true
        forceActiveFocus()
        Sounds.play("open")
    }
    function close() {
        if (!opened) return
        opened = false
        Sounds.play("close")
        closed()
    }
    function move(dir) {
        var next = index + dir
        if (next < 0 || next >= previews.length) {
            Sounds.play("edge")
            return
        }
        index = next
        Sounds.play("move")
    }
    function choose() {
        if (busy) return
        if (index === current) {         // rien ne change
            close()
            return
        }
        busy = true
        Sounds.play("select")
        chosen(index)
    }

    visible: opacity > 0
    opacity: opened ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.setFade; easing.type: Easing.OutCubic } }

    Keys.onPressed: function(event) {
        event.accepted = true            // plein écran : rien ne traverse
        switch (event.key) {
        case Qt.Key_Left: move(-1); break
        case Qt.Key_Right: move(1); break
        case Qt.Key_Return: case Qt.Key_Enter: if (!event.isAutoRepeat) choose(); break
        case Qt.Key_Escape: close(); break
        }
    }

    Rectangle { anchors.fill: parent; color: Theme.background; opacity: Theme.artPickVeil }
    MouseArea { anchors.fill: parent; enabled: root.opened }

    Column {
        x: Theme.artPickSide; y: Theme.artPickTop
        spacing: Theme.space2
        Text {
            textFormat: Text.PlainText
            text: (root.cover ? qsTr("Jaquette · %1") : qsTr("Fond · %1")).arg(root.gameName)
            color: Theme.ink
            font.family: Theme.fontUi; font.pixelSize: Theme.artPickTitleSize; font.weight: Font.Bold
        }
        Text {
            text: root.cover ? qsTr("L’image du jeu dans le carrousel.") : qsTr("L’image derrière le jeu, à l’accueil et sur sa fiche.")
            color: Theme.ink2
            font.family: Theme.fontUi; font.pixelSize: Theme.artPickSubSize; font.weight: Font.Medium
        }
    }

    ListView {
        id: strip
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: Theme.artPickCenterOffset
        width: parent.width
        height: root.itemHeight
        orientation: ListView.Horizontal
        spacing: Theme.artPickGap
        interactive: false
        model: root.previews.length
        currentIndex: root.index
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: (width - root.itemWidth) / 2
        preferredHighlightEnd: (width + root.itemWidth) / 2
        highlightMoveDuration: Theme.reducedMotion ? 0 : Theme.coverMove

        delegate: Item {
            id: shot
            required property int index
            readonly property bool selected: index === root.index
            readonly property string url: root.previews[index] || ""
            width: root.itemWidth; height: root.itemHeight
            scale: selected ? 1 : Theme.artPickSideScale
            opacity: selected ? 1 : Theme.artPickDim
            Behavior on scale { NumberAnimation { duration: Theme.durFocus; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: Theme.durFocus } }

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusCover
                color: Theme.glassPill
                Text {
                    anchors.centerIn: parent
                    visible: picture.status !== Image.Ready
                    text: shot.url === "" ? "…" : qsTr("Indisponible")
                    color: Theme.ink3
                    font.family: Theme.fontUi; font.pixelSize: Theme.artPickSubSize; font.weight: Font.Medium
                }
            }
            Image {
                id: picture
                anchors.fill: parent
                source: shot.url === "-" ? "" : shot.url   // (« - » : le PC ne l'a pas servie)
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                // (le canevas est agrandi : l'image décodée à la taille de l'écran)
                sourceSize.width: Math.round(root.itemWidth * Math.max(1, Theme.scale))
                visible: status === Image.Ready
                layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
                layer.textureSize: Qt.size(Math.ceil(width * Theme.scale), Math.ceil(height * Theme.scale))
                layer.smooth: true
                layer.effect: MultiEffect { maskEnabled: true; maskSource: mask; maskThresholdMin: 0.5; maskSpreadAtMin: 1 }
            }
            Rectangle {
                id: mask
                anchors.fill: parent; radius: Theme.radiusCover
                visible: false; layer.enabled: true; layer.smooth: true
            }
            Rectangle {                  // l'anneau de l'image choisie
                anchors.fill: parent
                anchors.margins: -Theme.artPickRing * 2
                radius: Theme.radiusCover + Theme.artPickRing * 2
                color: "transparent"
                border.width: Theme.artPickRing; border.color: Theme.accent
                visible: shot.selected
            }
            Rectangle {                  // « Actuelle »
                visible: shot.index === root.current
                anchors { left: parent.left; bottom: parent.bottom; margins: Theme.space2 }
                width: badge.implicitWidth + 2 * Theme.space2; height: badge.implicitHeight + Theme.space2
                radius: height / 2
                color: Theme.accentSoft
                Text {
                    id: badge
                    anchors.centerIn: parent
                    text: qsTr("Actuelle")
                    color: Theme.ink
                    font.family: Theme.fontUi; font.pixelSize: Theme.artPickSubSize; font.weight: Font.DemiBold
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (shot.selected) root.choose()
                    else { root.index = shot.index; Sounds.play("move") }
                }
            }
        }
    }

    ControllerLegend {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.artPickLegendBottom - height
        hints: [ { glyph: "←→", label: qsTr("Parcourir") },
                 { glyph: "A", label: root.busy ? qsTr("Envoi au PC…") : qsTr("Choisir") },
                 { glyph: "B", label: qsTr("Retour") } ]
        onTriggered: function(glyph) { if (glyph === "A") root.choose(); else if (glyph === "B") root.close() }
    }
}
