import QtQuick
import "../../../../app/gui/console"

// Choix de la jaquette ou du fond (ArtPicker), sur les images de démo de art/ :
//
//   ./shot.sh /tmp/a.png view=ArtPickerDemo delay=1200            (jaquettes, la 2e choisie)
//   ./shot.sh /tmp/a.png view=ArtPickerDemo kind=bg delay=1200    (fonds)
Item {
    id: demo
    property var args: ({})
    width: 1280; height: 800

    Rectangle { anchors.fill: parent; color: Theme.background }
    Image { anchors.fill: parent; source: "art/elden.jpg"; fillMode: Image.PreserveAspectCrop; opacity: 0.6 }

    ArtPicker {
        id: picker
        anchors.fill: parent
        Component.onCompleted: {
            var kind = demo.args.kind || "cover"
            var art = kind === "cover" ? ["elden.jpg", "hollow.jpg", "hades2.jpg", ""] : ["elden.jpg", "bg3.jpg", "rdr2.jpg", "-"]
            open("Elden Ring", kind, art.length, 0)
            previews = art.map(function(f) { return f === "" || f === "-" ? f : Qt.resolvedUrl("art/" + f) })
            index = 1
        }
    }
}
