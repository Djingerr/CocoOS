import QtQuick
import "../../../../app/gui/console"
import "../../../../app/gui/console/settings"

// Réglages › Micro, comparée aux captures R (docs/design/micro/reference/png). Depuis ce dossier :
//   ./shot.sh /tmp/r.png view=MicSettingsDemo
Item {
    id: root
    width: 1280; height: 800
    property var args: ({})

    QtObject {
        id: mic
        property bool muted: false
        property real levelDb: root.args.db !== undefined ? Number(root.args.db) : -13
        property real peakDb: -90 // R1–R3 sont figées sans trait de crête
        property int levelState: levelDb < -24 ? 1 : levelDb < -9 ? 2 : levelDb < -3 ? 3 : 4
    }
    readonly property var onOff: ["Désactivé", "Activé"]
    Rectangle { anchors.fill: parent; color: "black" }
    SettingsScreen {
        id: settings
        anchors.fill: parent
        deviceName: "Console de Coco"
        deviceInfo: "CocoOS 1.2 · 82 % · 41 Go libres"
        timeText: "21:42"
        batteryPercent: 82
        pages: [
            { key: "wifi", label: "Wi-Fi", value: "Livebox-7A3C", tile: { color: Theme.setTileWifi, icon: "sun" }, group: "net", rows: [] },
            { key: "screen", label: "Écran et son", tile: { color: Theme.setTileScreen, icon: "sun" }, group: "device", rows: [] },
            { key: "mic", label: "Micro", value: "Activé", tile: { color: Theme.setTileMic, icon: "mic" }, group: "device", metrics: Theme.listMicro, rows: [
                { key: "mic:send", label: "Envoyer le micro au PC", height: Theme.micRowTwoLine, toggle: true, options: onOff, index: 1, group: "a",
                  section: "Micro de la console", sub: "PC-Salon · micro virtuel prêt" },
                { key: "mic:source", label: "Source", height: Theme.micRowSource, group: "a", index: 0,
                  options: ["Automatique · casque si branché", "Micro de la console", "Micro du casque"] },
                { key: "mic:level", label: "Niveau d'entrée", meter: mic, height: Theme.micRowHeight, group: "b", section: "Niveau" },
                { key: "mic:gain", label: "Volume du micro", slider: true, inline: true, height: Theme.micRowTwoLine, value: 72, min: 0, max: 100, step: 5, stops: [25, 50, 75], format: "%1 %", group: "b" },
                { key: "mic:listen", label: "M'écouter", height: Theme.micRowListen, toggle: true, options: onOff, index: 1, group: "b",
                  sub: "Disponible ici et dans le panneau du micro. Jamais en jeu : s'arrête dès que vous quittez cette page." },
                { key: "mic:badge", label: "Pastille en jeu", height: Theme.micRowTwoLine, toggle: true, options: onOff, index: 1, group: "c",
                  section: "Témoins et alertes", sub: "Dans le coin de l'écran quand le micro est coupé" },
                { key: "mic:voice", label: "Prévenir si je parle micro coupé", height: Theme.micRowTwoLine, toggle: true, options: onOff, index: 1, group: "c",
                  sub: "« Vous parlez ? Votre micro est coupé. »" } ] }
        ]
        Component.onCompleted: { open("mic"); focusContent(true); content.current = 3 } // le volume, comme R1
    }
}
