import QtQuick

// Une saisie depuis le téléphone (PhoneUpload) hors du choix d'image : le code QR à scanner en
// plein écran, son adresse dessous ; B revient (`cancelled`). L'appelant ouvre la page web
// (PhoneUpload.start) et donne `url` et `rows` (SystemStatus.qrRows) ; `url` vide : fermé.
FocusScope {
    id: root

    property string title
    property string url
    property var rows: []
    property bool busy: false            // la réponse part au PC

    readonly property bool opened: url !== ""
    // Un texte attendu (une clé) : Y le fait saisir à la manette, si le téléphone n'est pas sur le
    // même réseau que la console (la page n'est servie que sur le réseau local).
    property bool typeable: false
    signal cancelled()
    signal typeRequested()

    visible: opened
    Keys.onPressed: function(event) {
        event.accepted = true            // plein écran : rien ne traverse
        if (event.isAutoRepeat || root.busy) return
        if (event.key === Qt.Key_Escape) root.cancelled()
        else if (event.key === Qt.Key_Hangup && root.typeable) root.typeRequested()
    }

    Rectangle { anchors.fill: parent; color: Theme.background }
    MouseArea { anchors.fill: parent }
    Column {
        anchors.centerIn: parent
        spacing: Theme.qrUrlGap
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: root.busy ? qsTr("Envoi au PC…") : root.title
            color: Theme.ink
            font.family: Theme.fontUi; font.pixelSize: Theme.artPickTitleSize; font.weight: Font.Bold
        }
        QrCard {
            anchors.horizontalCenter: parent.horizontalCenter
            rows: root.rows
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: root.url
            color: Theme.ink2
            font.family: Theme.fontUi; font.pixelSize: Theme.artPickSubSize; font.weight: Font.Medium
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: qsTr("Votre téléphone doit être sur le même Wi-Fi que la console.")
            color: Theme.ink3
            font.family: Theme.fontUi; font.pixelSize: Theme.artPickSubSize; font.weight: Font.Medium
        }
    }
    ControllerLegend {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.artPickLegendBottom - height
        hints: (root.typeable ? [ { glyph: "Y", label: qsTr("Saisir à la manette") } ] : [])
               .concat([ { glyph: "B", label: qsTr("Retour") } ])
        onTriggered: function(glyph) {
            if (glyph === "B") root.cancelled()
            else if (glyph === "Y") root.typeRequested()
        }
    }
}
