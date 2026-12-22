import QtQuick

// « Qui joue ? » : les profils en grands avatars ronds, plus une tuile « Ajouter ». Gauche / droite
// choisissent, A valide (`chosen(id)`, ou `addRequested()`), B referme. Modal, remplit son parent.
FocusScope {
    id: root

    property var profiles: []            // [{ id, name, color, photo }]
    property string activeId: ""
    property bool addable: true          // la tuile « Ajouter »
    property bool opened: false
    property int focusedIndex: 0
    property bool pressing: false
    readonly property int count: profiles.length + (addable ? 1 : 0)

    signal chosen(string id)
    signal addRequested()
    signal closed()
    signal dismissed()                   // fermé par B (sans choix)

    property real reveal: opened ? 1 : 0
    Behavior on reveal { NumberAnimation { duration: Theme.reducedMotion ? Theme.reducedSpring.duration : Theme.sheetSlide; easing.type: Theme.easeQuint } }
    visible: opened || reveal > 0
    opacity: reveal

    function open() {
        focusedIndex = Math.max(0, profiles.findIndex(function(p) { return p.id === activeId }))
        pressing = false
        opened = true
        forceActiveFocus()
        Sounds.play("open")
    }
    function close() {
        if (!opened) return
        opened = false
        pressing = false
        Sounds.play("close")
        dismissed()
        closed()
    }
    function activate() {
        pressing = false
        opened = false
        Sounds.play("select")
        if (focusedIndex < profiles.length) chosen(profiles[focusedIndex].id)
        else addRequested()
        closed()
    }
    function step(dir) {
        var next = focusedIndex + dir
        if (next < 0 || next >= count) { Sounds.play("edge"); return }
        focusedIndex = next
        pressing = false
        Sounds.play("move")
    }

    Keys.onPressed: function(event) {
        event.accepted = true
        if (!opened) return
        if (event.key === Qt.Key_Left) step(-1)
        else if (event.key === Qt.Key_Right) step(1)
        else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !event.isAutoRepeat) pressing = true
        else if (event.key === Qt.Key_Escape && !event.isAutoRepeat) close()
    }
    Keys.onReleased: function(event) {
        event.accepted = true
        if (opened && pressing && !event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter))
            activate()
    }

    Rectangle { anchors.fill: parent; color: Theme.scrim(Theme.whoVeil) }
    MouseArea { anchors.fill: parent; onClicked: root.close() }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.2
        textFormat: Text.PlainText
        text: qsTr("Qui joue ?")
        color: Theme.ink
        font.family: Theme.fontUi; font.pixelSize: Theme.whoTitleSize; font.weight: Font.DemiBold
        font.letterSpacing: -0.03 * Theme.whoTitleSize
    }

    Row {
        id: tiles
        anchors.centerIn: parent
        spacing: Theme.whoGap
        Repeater {
            model: root.count
            Item {
                id: tile
                required property int index
                readonly property bool isAdd: index >= root.profiles.length
                readonly property var info: isAdd ? null : root.profiles[index]
                readonly property bool focused: root.opened && root.focusedIndex === index
                readonly property bool current: !isAdd && info.id === root.activeId
                width: Theme.whoAvatar + 2 * Theme.whoPad
                height: Theme.whoAvatar + 2 * Theme.whoPad + Theme.whoNameGap + Theme.whoNameSize * 2
                scale: focused ? (root.pressing ? 0.96 : 1.06) : 1
                Behavior on scale { NumberAnimation { duration: Theme.hoverFade; easing.type: Easing.OutCubic } }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: root.focusedIndex = tile.index
                    onClicked: { root.focusedIndex = tile.index; root.activate() }
                }
                Item {
                    id: face
                    x: Theme.whoPad; y: Theme.whoPad
                    width: Theme.whoAvatar; height: Theme.whoAvatar
                    ProfileAvatar {
                        anchors.fill: parent
                        visible: !tile.isAdd
                        size: Theme.whoAvatar
                        name: tile.info ? tile.info.name : ""
                        photo: tile.info ? (tile.info.photo || "") : ""
                        color: tile.info ? tile.info.color : Theme.accent
                        ring: tile.current
                    }
                    FocusRing { shown: tile.focused }
                    Rectangle {
                        anchors.fill: parent
                        visible: tile.isAdd
                        radius: width / 2
                        color: Theme.inkA(0.08)
                        border.width: 2; border.color: Theme.inkA(0.3)
                        Text {
                            anchors.centerIn: parent
                            text: "+"
                            color: Theme.ink
                            font.family: Theme.fontUi; font.pixelSize: Theme.whoAvatar * 0.5; font.weight: Font.Light
                        }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: face.y + face.height + Theme.whoNameGap
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    text: tile.isAdd ? qsTr("Ajouter") : tile.info.name
                    color: tile.focused ? Theme.ink : Theme.ink2
                    font.family: Theme.fontUi; font.pixelSize: Theme.whoNameSize; font.weight: Font.Medium
                }
            }
        }
    }

    ControllerLegend {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.legendBottomCoco - height
        spacing: Theme.offlineLegendGap
        textSize: Theme.legendSizeCoco
        glyphGap: Theme.legendGlyphGapCoco
        hints: [ { glyph: "A", label: qsTr("Choisir") }, { glyph: "B", label: qsTr("Fermer") } ]
    }
}
