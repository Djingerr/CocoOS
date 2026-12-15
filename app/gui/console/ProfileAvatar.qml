import QtQuick
import QtQuick.Effects
import "Profiles.js" as Profiles

// L'avatar d'un profil : sa photo en rond, ou l'initiale de son nom sur sa couleur.
Item {
    id: root

    property string name: ""
    property string photo: ""
    property color color: Theme.accent
    property real size: 48
    property bool ring: false            // cerne l'avatar (profil actif, focus)

    width: size; height: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: root.color
        visible: img.status !== Image.Ready
        Text {
            anchors.centerIn: parent
            text: Profiles.initial(root.name)
            color: "#141416"
            font.family: Theme.fontUi
            font.weight: Font.DemiBold
            font.pixelSize: root.size * 0.46
        }
    }
    Image {
        id: img
        anchors.fill: parent
        source: root.photo
        sourceSize: Qt.size(Math.ceil(root.size * 2), Math.ceil(root.size * 2))
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        visible: status === Image.Ready
        layer.enabled: visible
        layer.smooth: true
        layer.effect: MultiEffect { maskEnabled: true; maskSource: mask; maskThresholdMin: 0.5; maskSpreadAtMin: 1 }
    }
    Rectangle {
        id: mask
        anchors.fill: parent; radius: width / 2
        visible: false; layer.enabled: true; layer.smooth: true
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: root.ring ? Math.max(2, root.size / 20) : 0
        border.color: Theme.ink
    }
}
