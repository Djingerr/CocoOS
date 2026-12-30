import QtQuick

// Aperçu des vrais dessins QPainter, sans SDL, flux ni capture. Tout état reste dans ce composant.
FocusScope {
    id: root
    property var renderer
    property string layout: ""
    property bool opened: false
    property int scene: 0
    property bool muted: false
    property real gain: 0.7
    property int level: 2
    property int row: 1
    property bool listening: false
    property bool badge: true
    property bool headset: true
    property bool aHeld: false
    property string picture: ""
    readonly property var scenes: [qsTr("Centre de contrôle"), qsTr("Panneau du micro"), qsTr("Micro coupé"),
        qsTr("Micro activé"), qsTr("Voix détectée"), qsTr("Casque branché"), qsTr("PC indisponible"),
        qsTr("Micro rétabli"), qsTr("Pastille en jeu"), qsTr("Rappel au retour"),
        qsTr("Panneau sans casque"), qsTr("Casque débranché"), qsTr("Premier usage"),
        qsTr("Appui maintenu"), qsTr("M'écouter s'est arrêté")]
    signal closed()
    // Le dialogue est un enfant de ce FocusScope : fermé, il garde le focus interne et avale les touches
    // (un `forceActiveFocus()` sur ce parent ne le lui retire pas).
    function takeFocus() { intro.focus = false; forceActiveFocus() }

    readonly property bool present: opened
    visible: present
    function refresh() {
        if (opened && renderer) picture = renderer({ scene: scene, muted: muted, gain: gain, level: level,
            row: row, listening: listening, badge: badge, headset: headset, layout: layout,
            width: Math.round(view.width * Screen.devicePixelRatio), height: Math.round(view.height * Screen.devicePixelRatio) })
    }
    function open() { scene = 0; listening = false; opened = true; forceActiveFocus(); refresh() }
    function close() { hold.stop(); aHeld = false; listening = false; opened = false; intro.close(); picture = ""; closed() }
    function moveScene(direction) {
        hold.stop(); aHeld = false; listening = false
        scene = (scene + direction + scenes.length) % scenes.length
        listening = scene === 10
        refresh()
        var cue = { 2: "mic_off", 3: "mic_on", 4: "notification" }[scene]
        Sounds.play(cue || "move")
        if (scene === 12) intro.open()
        else { intro.close(); takeFocus() }
    }
    function panel() { hold.stop(); aHeld = false; scene = 1; row = 1; listening = false; intro.close(); takeFocus(); refresh() }
    function back() {
        if (scene === 1 || scene === 10) { scene = 0; listening = false; refresh() }
        else close()
    }
    function activate() {
        var wasMuted = muted
        var inPanel = scene === 1 || scene === 10      // (la ligne `row` ne compte que dans le panneau)
        if (scene === 12) { intro.activate(); return }
        if ([2, 4, 8, 9].indexOf(scene) >= 0) { muted = false; scene = 3 }
        else if (scene === 3 || scene === 7) { muted = true; scene = 2 }
        else if (scene === 5 || scene === 11) scene = scene === 5 ? 11 : 5
        else if (scene === 6) scene = 7 // rétablissement simulé, aucune requête vers le PC
        else if ((scene !== 1 && scene !== 10) || row === 0) { muted = !muted; if (muted) listening = false }
        else if (row === 2) Sounds.play(muted || listening ? "toggle_off" : "toggle_on")
        else if (row === 3) Sounds.play(badge ? "toggle_off" : "toggle_on")
        if (muted !== wasMuted) Sounds.play(muted ? "mic_off" : "mic_on")
        else if (inPanel && row === 2) listening = !muted && !listening
        else if (inPanel && row === 3) badge = !badge
        refresh()
    }
    function direction(key) {
        if (scene !== 1 && scene !== 10) return
        if (key === Qt.Key_Up) row = Math.max(0, row - 1)
        else if (key === Qt.Key_Down) row = Math.min(3, row + 1)
        else if (row === 1) gain = Math.max(0, Math.min(1, Math.round(gain * 20 + (key === Qt.Key_Right ? 1 : -1)) / 20))
        refresh()
    }
    Timer { id: hold; interval: Theme.micPreviewHold; onTriggered: root.panel() }
    Keys.onPressed: function(event) {
        event.accepted = true
        if (event.isAutoRepeat) return
        switch (event.key) {
        case Qt.Key_Escape: back(); break
        case Qt.Key_PageUp: moveScene(-1); break
        case Qt.Key_PageDown: moveScene(1); break
        // (la manette : X → Key_Menu, Y et Start → Key_Hangup)
        case Qt.Key_Backspace:
        case Qt.Key_Menu: panel(); break
        case Qt.Key_Hangup: level = (level + 1) % 5; Sounds.play("tick"); refresh(); break
        case Qt.Key_Return:
        case Qt.Key_Enter: aHeld = true; if (scene === 0) hold.start(); break
        case Qt.Key_Up: case Qt.Key_Down: case Qt.Key_Left: case Qt.Key_Right: direction(event.key); break
        }
    }
    Keys.onReleased: function(event) {
        event.accepted = true
        if (!event.isAutoRepeat && aHeld && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
            hold.stop(); aHeld = false; activate()
        }
    }
    onActiveFocusChanged: if (!activeFocus) { hold.stop(); aHeld = false; listening = false }
    Rectangle { anchors.fill: parent; color: Theme.background }
    onWidthChanged: refresh()
    onHeightChanged: refresh()
    Image {
        id: view
        anchors { top: parent.top; left: parent.left; right: parent.right; bottom: parent.bottom }
        anchors.bottomMargin: Theme.micPreviewBarHeight * Theme.scale
        source: root.picture
        fillMode: Image.PreserveAspectFit
        cache: false
        asynchronous: false
        onStatusChanged: if (status === Image.Ready) console.info("[console-ui] Aperçu micro : rendu prêt (sans capture)")
    }
    ConsoleDialog {
        id: intro
        anchors.fill: parent
        centered: true
        title: qsTr("Votre micro est partagé")
        message: qsTr("%1 entend le micro de la console : chat vocal, jeux, appels. Coupez-le à tout moment avec le bouton micro.").arg("PC-Salon")
        yKey: "settings"
        actions: [{key: "ok", label: qsTr("Compris")}, {key: "settings", label: qsTr("Réglages du micro")}]
        onChosen: function(key) {
            if (key === "settings") root.close()
        }
        onClosed: {
            if (root.opened && root.scene === 12) {
                root.scene = 0; root.refresh(); root.takeFocus()
            }
        }
    }
    Rectangle {
        id: bar
        z: 1
        // Posée à la racine, hors du canevas mis à l'échelle : elle se met à l'échelle elle-même, par son coin bas gauche.
        width: root.width / Theme.scale; height: Theme.micPreviewBarHeight
        y: root.height - height
        scale: Theme.scale; transformOrigin: Item.BottomLeft
        color: Theme.background
        Text {
            x: Theme.micPreviewMargin; y: Theme.micPreviewGap
            text: qsTr("Aperçu — aucune capture ni aucun son envoyé") + " · " + root.scenes[root.scene]
            color: Theme.ink2
            font.family: Theme.fontUi; font.pixelSize: Theme.micPreviewLabelSize
        }
        Row {
            x: Theme.micPreviewMargin
            anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.micPreviewGap
            spacing: Theme.micPreviewGap
            Repeater {
                // (l'ordre de ControllerLegend : B en dernier)
                model: [{glyph: "LB", text: qsTr("Vue précédente"), key: "previous"},
                    {glyph: "RB", text: qsTr("Vue suivante"), key: "next"},
                    {glyph: "A", text: qsTr("Basculer"), key: "toggle"},
                    {glyph: "X", text: qsTr("Panneau"), key: "panel"},
                    {glyph: "Y", text: qsTr("Niveau"), key: "level"},
                    {glyph: "B", text: qsTr("Retour"), key: "back"}]
                PillButton {
                    required property var modelData
                    glyph: modelData.glyph; label: modelData.text
                    labelSize: Theme.micPreviewLabelSize
                    height: Theme.micPreviewButtonHeight
                    onClicked: {
                        if (modelData.key === "back") root.back()
                        else if (modelData.key === "previous") root.moveScene(-1)
                        else if (modelData.key === "next") root.moveScene(1)
                        else if (modelData.key === "toggle") root.activate()
                        else if (modelData.key === "panel") root.panel()
                        else { root.level = (root.level + 1) % 5; Sounds.play("tick"); root.refresh() }
                    }
                }
            }
        }
    }
}
