import QtQuick
import "../../../../app/gui/console"

// E1, carte centrée, sur le fond `image` (compare_panel.py fond). Comparée à E_alertes.
Item {
    property var args: ({})
    Image { anchors.fill: parent; source: parent.args.image || "" }
    ConsoleDialog {
        anchors.fill: parent
        centered: true
        title: "Votre micro est partagé"
        message: "PC-Salon entend le micro de la console : chat vocal, jeux, appels. Coupez-le à tout moment avec le bouton micro."
        yKey: "settings"
        actions: [{ key: "ok", label: "Compris" }, { key: "settings", label: "Réglages du micro" }]
        Component.onCompleted: open()
    }
}
