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
    signal cancelled()

    visible: opened
    Keys.onPressed: function(event) {
        event.accepted = true            // plein écran : rien ne traverse
        if (event.key === Qt.Key_Escape && !event.isAutoRepeat) root.cancelled()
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
    }
    ControllerLegend {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.artPickLegendBottom - height
        hints: [ { glyph: "B", label: qsTr("Retour") } ]
        onTriggered: function(glyph) { if (glyph === "B") root.cancelled() }
    }
}
