import QtQuick
import QtTest
import "../../../../app/gui/console"

// Les lignes d'information (réseau connecté, Nom, Version…) ne se choisissent pas : la manette,
// le clavier et la souris les sautent ; en remontant tout en haut, la liste les montre quand même.
Item {
    width: 600; height: 400
    SettingsList {
        id: list
        width: 500; height: 200
        metrics: Theme.listSettings
        focus: true
        rows: [ { key: "current", info: true, label: "Maison", group: "a" },
                { key: "name", label: "Nom", value: "Console", group: "a" },
                { key: "r1", label: "Ligne 1", action: true, group: "b" },
                { key: "version", label: "Version", value: "Alpha", group: "b" },
                { key: "r2", label: "Ligne 2", options: ["Non", "Oui"], index: 0, group: "b" },
                { key: "about", label: "À propos", value: "…", group: "c" } ]
    }
    SettingsList {
        id: onlyInfo
        y: 220
        width: 500; height: 150
        metrics: Theme.listSettings
        rows: [ { key: "state", label: "État", value: "En charge", group: "a" },
                { key: "time", label: "Pleine dans", value: "1 h", group: "a" } ]
    }
    TestCase {
        name: "SettingsListInfo"
        when: windowShown
        function test_infoRowsAreSkipped() {
            list.forceActiveFocus()
            list.reset()
            compare(list.currentRow.key, "r1")              // la première ligne choisissable
            compare(list.scroll, 0)                         // le début de la page reste visible
            keyClick(Qt.Key_Down)
            compare(list.currentRow.key, "r2")              // « Version » sautée
            keyClick(Qt.Key_Down)
            compare(list.currentRow.key, "r2")              // « À propos » : la butée
            tryCompare(list, "scroll", list.contentHeight - list.height)   // la fin se voit quand même
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Up)
            compare(list.currentRow.key, "r1")
            tryCompare(list, "scroll", 0)                   // tout en haut : le réseau connecté et le nom
            // La souris non plus : ni sélection au survol, ni au clic.
            var at = list.rowY(1) + list.rowHeight(1) / 2
            mouseMove(list, 100, at - 5)
            mouseMove(list, 100, at + 5)
            mouseClick(list, 100, at)
            compare(list.currentRow.key, "r1")
        }
        function test_onlyInfoRows() {
            onlyInfo.forceActiveFocus()
            onlyInfo.reset()
            verify(!onlyInfo.anySelectable())
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)                         // rien ne bouge, rien ne casse
            compare(onlyInfo.current, 0)
            compare(onlyInfo.scroll, 0)
        }
    }
}
