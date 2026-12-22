import QtQuick
import QtQuick.Effects
import ".."

// Réglages plein écran (ReglagesWifi, ReglagesManettes, ReglagesEcranSon, ReglagesGeneral) :
// à gauche le titre, la carte de la console et le menu des rubriques (tuiles de couleur) ; à
// droite la page de la rubrique choisie, en listes groupées (SettingsList). La page suit la
// rubrique en focus ; → ou A entrent dans la page, LB / RB passent du menu à la page et
// retour, B revient au menu puis referme. Aucune dépendance Moonlight.
//
// Les rubriques : `pages` ([{ key, label, tile: { color, icon }, value, badge, group, rows }],
// `rows` : lignes de SettingsList ; `group` regroupe les rubriques voisines dans une carte du
// menu). Rien n'est gardé ici : `changed`, `actionRequested` et `holdCompleted` signalent les
// choix de la page, à l'appelant de les appliquer et de mettre `pages` à jour.
FocusScope {
    id: root

    property var pages: []
    readonly property int page: menu.current
    readonly property var rows: pages[page] ? pages[page].rows : []
    // La page affichée : elle suit `page` une image plus tard au menu (le temps de photographier
    // l'ancienne, cf. pageOut), aussitôt qu'on entre dans la page.
    property int shownPage: 0
    // La carte de la console : son nom, puis « CocoOS · 82 % · 41 Go libres ».
    property string deviceName
    property string deviceInfo
    // En haut à droite : l'heure, le Wi-Fi (0 à 4 ; -1 : masqué), la batterie (-1 : masquée).
    property string timeText
    property int signalStrength: -1
    property int batteryPercent: -1

    signal changed(string key, int value)
    signal actionRequested(string key)
    signal holdCompleted(string key)
    signal closed()

    property bool opened: false
    property bool contentFocused: false          // la page a la manette (sinon le menu)
    readonly property alias menu: menu
    readonly property alias content: content

    // Ouvre les réglages sur la rubrique `key` (la première par défaut), le menu en main.
    function open(key) {
        var at = pages.findIndex(function(p) { return p.key === key })
        menu.reset()
        menu.current = Math.max(0, at)
        showPage()
        content.reset()
        contentFocused = false
        opened = true
        forceActiveFocus()
        Sounds.play("open")
    }
    function close() {
        if (!opened) return
        showPage()
        content.stopAll()
        opened = false
        Sounds.play("close")
        closed()
    }
    // Passe du menu à la page (`on`) ou de la page au menu.
    function focusContent(on) {
        // (une page vide, ou de lignes d'information seulement — « Aucun réseau trouvé », Batterie —,
        // ne prend pas la main)
        if (on) showPage()
        if (on && !content.anySelectable()) {
            Sounds.play("edge")
            return
        }
        if (on === contentFocused) return
        if (on) content.reset()
        contentFocused = on
        Sounds.play("move")
    }

    // Autre rubrique : sa page remplace la précédente sans animer ses valeurs, en fondu
    // (setPageFade) ; l'ancienne, photographiée une fois, s'efface par-dessus (setPageOut). La
    // photo se prend à l'image qui suit le choix, la nouvelle page s'affiche à l'image d'après ; au
    // menu tenu (page encore en fondu), réduire les animations ou réglages fermés : pas de photo.
    onPageChanged: {
        if (opened && !Theme.reducedMotion && !pageOut.active && pageArea.opacity === 1) {
            pageOut.active = true
            pageSwap.frames = 0
            pageSwap.start()
        } else if (!pageSwap.running) {
            showPage()
        }
    }
    function showPage() {
        pageSwap.stop()
        if (shownPage === page) return
        shownPage = page
        content.reset()
        pageFade.restart()
        if (pageOut.item) pageOut.item.leave()
    }
    FrameAnimation {
        id: pageSwap
        property int frames: 0
        // (1re image : la photo est prise au rendu qui suit ; 2e : la nouvelle page peut venir)
        onTriggered: if (++frames >= 2) root.showPage()
    }
    NumberAnimation {
        id: pageFade
        target: pageArea; property: "opacity"; from: 0; to: 1
        duration: Theme.setPageFade
    }

    Keys.onPressed: function(event) {
        event.accepted = true    // réglages ouverts : rien ne traverse vers l'accueil
        if (event.isAutoRepeat) return
        switch (event.key) {
        case Qt.Key_Escape:
            if (contentFocused) focusContent(false)
            else close()
            break
        case Qt.Key_PageUp:          // LB / RB : le menu ↔ la page
        case Qt.Key_PageDown:
            focusContent(!contentFocused)
            break
        }
    }

    visible: opacity > 0
    opacity: opened ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.setFade; easing.type: Easing.OutCubic } }

    Rectangle { anchors.fill: parent; color: Theme.background }
    MouseArea { anchors.fill: parent; enabled: root.opened }   // rien ne passe à l'accueil dessous
    // Lueur bleutée, en haut à gauche.
    Glow {
        x: Theme.setGlowRect.x; y: Theme.setGlowRect.y
        width: Theme.setGlowRect.width; height: Theme.setGlowRect.height
        color: Theme.setGlow
    }

    // --- À gauche : titre, carte de la console, menu ---
    Text {
        id: title
        x: Theme.setMenuX + 4; y: Theme.setTop
        height: Theme.setLineHeight
        verticalAlignment: Text.AlignVCenter
        text: qsTr("Réglages")
        color: Theme.ink
        font.family: Theme.fontUi; font.pixelSize: Theme.setTitleSize; font.weight: Font.DemiBold
        font.letterSpacing: -0.03 * Theme.setTitleSize
    }
    Rectangle {
        id: card
        x: Theme.setMenuX; y: title.y + title.height + Theme.setMenuTop
        width: Theme.setMenuWidth; height: Theme.setCardHeight
        radius: Theme.listMenu.radius + 2
        color: Theme.listMenu.fill
        Rectangle {
            id: cardIcon
            x: Theme.listMenu.padH + 2
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.setCardIcon; height: width
            radius: Theme.infoTileRadius
            color: Theme.setCardIconFill
            border.width: 1; border.color: Theme.hairlineStrong
            Image {
                anchors.centerIn: parent
                source: "../icons/console.svg"
                width: 30; height: 18
                sourceSize: Qt.size(width * Theme.scale * 2, height * Theme.scale * 2)
            }
        }
        Column {
            anchors.left: cardIcon.right; anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.listSubGap
            Text {
                text: root.deviceName
                color: Theme.ink
                font.family: Theme.fontUi; font.pixelSize: 16; font.weight: Font.DemiBold
            }
            Text {
                text: root.deviceInfo
                color: Theme.listSubInk
                font.family: Theme.fontUi; font.pixelSize: Theme.listSubSize; font.weight: Font.Medium
            }
        }
    }
    SettingsList {
        id: menu
        x: Theme.setMenuX
        y: card.y + card.height + Theme.listMenu.cardGap
        width: Theme.setMenuWidth; height: root.height - y
        metrics: Theme.listMenu
        highlighted: true
        sideExits: true
        live: root.opened
        focus: !root.contentFocused
        rows: root.pages.map(function(p) {
            return { key: p.key, label: p.label, tile: p.tile, value: p.value || "", badge: p.badge,
                     group: p.group, action: true }
        })
        onActionRequested: root.focusContent(true)
        onSideRequested: function(dir) { if (dir > 0) root.focusContent(true); else Sounds.play("edge") }
    }
    Rectangle {
        x: Theme.setDividerX; y: Theme.setDividerInset
        width: 1; height: root.height - 2 * Theme.setDividerInset
        color: Theme.setDivider
    }

    // --- En haut à droite : l'heure, le Wi-Fi, la batterie ---
    Row {
        anchors.right: parent.right; anchors.rightMargin: Theme.setContentRight
        y: Theme.setStatusTop
        height: Theme.setStatusHeight
        spacing: Theme.setStatusGap
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.timeText
            color: Theme.ink
            font.family: Theme.fontUi; font.pixelSize: 15; font.weight: Font.DemiBold; font.features: { "tnum": 1 }
        }
        Image {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.signalStrength >= 0
            source: root.signalStrength >= 3 ? "../icons/wifi.svg" : "../icons/wifi-weak.svg"
            width: 17; height: 12
            sourceSize: Qt.size(width * Theme.scale * 2, height * Theme.scale * 2)
            layer.enabled: Theme.light && visible; layer.effect: MultiEffect { colorization: 1; colorizationColor: Theme.ink }
        }
        Item {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.batteryPercent >= 0
            width: 25; height: 12
            Rectangle {
                width: 22; height: 12; radius: 3.5
                color: "transparent"
                border.width: 1; border.color: Theme.listSubInk
            }
            Rectangle {
                x: 1.5; y: 1.5; height: 9; radius: 2
                width: 19 * Math.max(0, Math.min(100, root.batteryPercent)) / 100
                color: Theme.ink
            }
            Rectangle { x: 23.3; y: 4; width: 1.6; height: 4; radius: 0.8; color: Theme.listSubInk }
        }
    }

    // --- À droite : la page ---
    Item {
        id: pageArea
        x: Theme.setContentX
        width: root.width - Theme.setContentX - Theme.setContentRight
        height: root.height
        Text {
            y: Theme.setTop
            height: Theme.setLineHeight
            verticalAlignment: Text.AlignVCenter
            text: root.pages[root.shownPage] ? root.pages[root.shownPage].label : ""
            color: Theme.ink
            font.family: Theme.fontUi; font.pixelSize: Theme.setPageTitleSize; font.weight: Font.DemiBold
            font.letterSpacing: -0.025 * Theme.setPageTitleSize
        }
        SettingsList {
            id: content
            y: Theme.setContentTop
            width: parent.width; height: Theme.setContentHeight
            rows: root.pages[root.shownPage] ? root.pages[root.shownPage].rows : []
            metrics: root.pages[root.shownPage] && root.pages[root.shownPage].metrics || Theme.listSettings
            highlighted: root.contentFocused
            live: root.opened
            focus: root.contentFocused
            onChanged: function(key, value) { root.changed(key, value) }
            onActionRequested: function(key) { root.actionRequested(key) }
            onHoldCompleted: function(key) { root.holdCompleted(key) }
        }
    }

    // L'ancienne page, figée (une seule passe de rendu), le temps de s'effacer ; sa texture est
    // libérée ensuite (Loader). Texture à la taille de l'écran : le canevas est mis à l'échelle.
    Loader {
        id: pageOut
        active: false
        x: pageArea.x; y: pageArea.y
        width: pageArea.width; height: pageArea.height
        sourceComponent: ShaderEffectSource {
            sourceItem: pageArea
            live: false
            // (en attendant la nouvelle page, la photo la remplace : superposées, les cartes
            // translucides se doublaient)
            hideSource: pageSwap.running
            smooth: true
            textureSize: Qt.size(Math.ceil(width * Theme.scale * Math.max(1, Screen.devicePixelRatio)),
                                 Math.ceil(height * Theme.scale * Math.max(1, Screen.devicePixelRatio)))
            function leave() { fadeOut.start() }
            NumberAnimation on opacity {
                id: fadeOut
                running: false
                to: 0; duration: Theme.setPageOut
                easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveExit
                onFinished: pageOut.active = false
            }
        }
    }

    ControllerLegend {
        anchors.right: parent.right; anchors.rightMargin: Theme.setContentRight
        y: root.height - Theme.setLegendBottom - height
        spacing: Theme.setLegendGap
        textSize: Theme.legendSizeCoco
        glyphGap: Theme.legendGlyphGapCoco
        pressing: root.contentFocused ? content.pressing : menu.pressing
        // Le menu : A ouvre la page, RB y passe. La page : ce que fait A sur la ligne (rien sur une
        // information) ; curseur en ligne : ce qu'il fait, comme les captures R de Réglages › Micro.
        hints: {
            var back = { glyph: "B", label: qsTr("Retour") }
            if (!root.contentFocused)    // (une page sans rien à choisir ne s'ouvre pas)
                return content.anySelectable() ? [ { glyph: "RB", label: qsTr("Page") }, { glyph: "A", label: qsTr("Ouvrir") }, back ]
                                               : [ back ]
            var a = content.aHint()
            if (content.currentRow && content.currentRow.inline) return [ back, a ]
            return [ { glyph: "LB", label: qsTr("Menu") } ].concat(a ? [a] : [], [back])
        }
        onTriggered: function(glyph) {
            if (glyph === "B") {
                if (root.contentFocused) root.focusContent(false)
                else root.close()
            } else if (glyph === "A") {
                if (root.contentFocused) content.activate(true)
                else root.focusContent(true)
            }
        }
    }
}
