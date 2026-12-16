import QtQuick
import QtTest
import "../../../../app/gui/console"

// La liste des réglages défile aussi à la molette (souris, pavé tactile), dans ses bornes.
Item {
    width: 600; height: 300
    SettingsList {
        id: list
        width: 500; height: 200
        metrics: Theme.listSettings
        rows: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map(function(i) { return { key: "r" + i, label: "Ligne " + i, action: true, group: "g" } })
    }
    TestCase {
        name: "SettingsListWheel"
        when: windowShown
        function test_wheelScrolls() {
            compare(list.scroll, 0)
            mouseWheel(list, 100, 100, 0, -240)
            tryVerify(function() { return list.scroll > 0 })
            for (var i = 0; i < 30; i++) mouseWheel(list, 100, 100, 0, -240)
            tryVerify(function() { return list.scroll === list.contentHeight - list.height })   // jamais au-delà
            for (i = 0; i < 30; i++) mouseWheel(list, 100, 100, 0, 240)
            tryCompare(list, "scroll", 0)
        }
    }
}
