import QtQuick
import QtTest
import "../../../../app/gui/console"

// HostPicker : noms longs élidés sans passer sous « Réveiller » / la coche ; avec beaucoup de PC,
// la liste défile et la ligne « Ajouter un PC » reste atteignable et visible.
Item {
    width: Theme.canvasWidth; height: Theme.canvasHeight

    HostPicker { id: picker; anchors.fill: parent }

    TestCase {
        name: "HostPicker"
        when: windowShown

        function find(item, pred, out) {
            if (pred(item)) out.push(item)
            var kids = item.children || []
            for (var i = 0; i < kids.length; i++) find(kids[i], pred, out)
            return out
        }
        function textWith(s) {
            return find(picker, function(i) { return i.text !== undefined && String(i.text).indexOf(s) === 0 }, [])
        }

        function manyHosts(n) {
            var list = []
            for (var i = 0; i < n; i++)
                list.push({ name: "PC-" + i, state: i === 1 ? "asleep" : "online", detail: "En ligne", current: i === 0 })
            return list
        }

        function init() { picker.close(); picker.hosts = []; wait(10) }

        function test_longNamesAreElidedBeforeTheBadge() {
            picker.hosts = [
                { name: "Le-PC-de-Jean-Christophe-au-rez-de-chaussee-de-la-Tour-XYZ0", state: "connected",
                  detail: "Connecté · 4 ms · une description vraiment trop longue pour tenir", current: true },
                { name: "Le-PC-de-Jean-Christophe-au-rez-de-chaussee-de-la-Tour-ABC1", state: "asleep", detail: "En veille" } ]
            picker.open(0)
            var names = textWith("Le-PC")
            compare(names.length, 2)
            verify(names[0].truncated && names[1].truncated)
            var wake = textWith("Réveiller")[0]
            var right = names[1].mapToItem(picker, names[1].width, 0).x
            verify(right <= wake.mapToItem(picker, 0, 0).x, "le nom passe sous « Réveiller »")
            var tick = names[0].mapToItem(picker, names[0].width, 0).x
            verify(tick <= Theme.canvasWidth - Theme.pickerRight - Theme.pickerPad - Theme.pickerCheck, "le nom passe sous la coche")
        }

        function test_shortNamesAreUntouched() {
            picker.hosts = manyHosts(2)
            picker.open(0)
            compare(textWith("PC-0")[0].truncated, false)
        }

        function test_addRowStaysReachableWithManyHosts() {
            picker.hosts = manyHosts(11)
            picker.open(0)
            for (var i = 0; i < 11; i++) keyClick(Qt.Key_Down)
            compare(picker.current, 11)
            var add = textWith("Ajouter un PC")[0]
            tryVerify(function() { return add.mapToItem(picker, 0, add.height).y <= Theme.canvasHeight },
                      Theme.sheetFocusMove + 500, "« Ajouter un PC » sous l'écran")
            verify(add.mapToItem(picker, 0, 0).y >= 0)
            for (var j = 0; j < 11; j++) keyClick(Qt.Key_Up)
            compare(picker.current, 0)
            wait(Theme.sheetFocusMove + 100)
            verify(textWith("PC-0")[0].mapToItem(picker, 0, 0).y > 0)
        }
    }
}
