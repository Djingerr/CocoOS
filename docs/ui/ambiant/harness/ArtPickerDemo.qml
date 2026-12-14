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
            mine = [false, true]
            index = demo.args.tile ? art.length : 1
            if (demo.args.phone) {   // le code QR affiché (modules factices)
                var rows = []
                for (var y = 0; y < 29; y++) {
                    var row = ""
                    for (var x = 0; x < 29; x++) row += (x * 7 + y * 13 + x * y) % 3 === 0 ? "1" : "0"
                    rows.push(row)
                }
                uploadQr = rows
                uploadTitle = "Scannez avec votre téléphone, sur le même Wi-Fi que la console"
                uploadUrl = "http://192.168.1.10:40000/0f3a9c1d5b7e2a4c6d8e0f1a2b3c4d5e"
            }
        }
    }
}
