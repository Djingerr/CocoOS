import QtQuick
import QtTest
import "../../../../app/gui/console"

// OfflineState : un nom de PC démesuré est raccourci sans perdre « est hors ligne », et la
// légende « ≡ Réglages réseau » agit comme les deux autres.
Item {
    width: Theme.canvasWidth; height: Theme.canvasHeight

    OfflineState { id: offline; anchors.fill: parent; hostName: "PC-Salon" }
    SignalSpy { id: network; target: offline; signalName: "networkRequested" }
    SignalSpy { id: wake; target: offline; signalName: "wakeRequested" }

    TestCase {
        name: "OfflineState"
        when: windowShown

        function find(item, pred, out) {
            if (pred(item)) out.push(item)
            var kids = item.children || []
            for (var i = 0; i < kids.length; i++) find(kids[i], pred, out)
            return out
        }

        function test_longNameKeepsTheSuffix() {
            offline.hostName = "Le-PC-de-Jean-Christophe-au-rez-de-chaussee-de-la-Tour-XYZ0"
            var t = find(offline, function(i) { return i.text !== undefined && String(i.text).indexOf("hors ligne") > 0 }, [])
            compare(t.length, 1)
            verify(t[0].text.indexOf("…") > 0 && t[0].text.indexOf("XYZ0") < 0)
            verify(t[0].implicitWidth <= Theme.homeTitleWidth, "titre : " + t[0].implicitWidth)
            offline.hostName = "PC-Salon"
            compare(t[0].text.indexOf("…"), -1)
        }

        function test_networkLegendIsWired() {
            var legends = find(offline, function(i) { return i.hints !== undefined }, [])
            compare(legends.length, 1)
            legends[0].triggered("≡")
            compare(network.count, 1)
            legends[0].triggered("A")
            compare(wake.count, 1)
        }
    }
}
