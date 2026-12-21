import QtQuick
import QtTest
import "../../../../app/gui/console"

// SwapBox : un texte remplacé ne reste jamais décalé, quel que soit l'enchaînement
// (glissement vertical interrompu par un horizontal, puis remplacement immédiat).
Item {
    width: 600; height: 400

    component Slot: Text {
        property var value
        text: value || ""
        font.pixelSize: 40
    }
    SwapBox {
        id: box
        width: 400; height: 60
        duration: 400
        exitDuration: 400
        Slot {}
        Slot {}
    }

    TestCase {
        name: "SwapBox"
        when: windowShown

        function settle() {
            wait(600)
            compare(box.currentItem.x, 0)
            compare(box.currentItem.y, 0)
            compare(box.currentItem.opacity, 1)
            compare(box.items[1 - box.front].opacity, 0)
        }

        // Défilement (y) interrompu par un changement de catégorie (x) : l'ancien décalage
        // vertical ne doit pas rester (titre coupé en haut, retour de Coco 2026-11-04).
        function test_axisChangeMidSwap() {
            box.animated = true
            box.axis = "y"
            box.value = "Premier"; box.key = "1"
            wait(30)
            box.value = "Deuxième"; box.key = "2"
            wait(120)                       // au milieu du glissement vertical
            box.axis = "x"
            box.value = "Troisième"; box.key = "3"
            wait(120)
            box.value = "Quatrième"; box.key = "4"
            settle()
            compare(box.currentItem.value, "Quatrième")
        }

        // `bleed` : la découpe déborde de la boîte en haut et en bas (accents, jambages, glissement),
        // pas sur les côtés ; à 0, elle reste au ras de la boîte.
        function test_bleedWidensTheClip() {
            var clipper = null
            for (var i = 0; i < box.children.length; i++) if (box.children[i].clip) clipper = box.children[i]
            verify(clipper)
            compare(clipper.y, 0); compare(clipper.height, box.height)
            box.bleed = 24
            compare(clipper.y, -24); compare(clipper.height, box.height + 48)
            compare(clipper.x, 0); compare(clipper.width, box.width)
            compare(box.currentItem.mapToItem(box, 0, 0).y, box.currentItem.y)   // contenu à sa place
            box.bleed = 0
        }

        // Deux changements rapprochés : l'exemplaire qui sortait encore est repris pour entrer, il
        // repart de son opacité au lieu de tomber à 0 (l'ancien texte ne disparaît pas d'un coup).
        function test_reusedOutgoingKeepsItsOpacity() {
            box.animated = true
            box.axis = "y"
            wait(600)
            box.value = "Sept"; box.key = "7"
            wait(60)
            var leaving = box.items[1 - box.front]
            var o = leaving.opacity
            verify(o > 0.3 && o < 1, "opacité sortante " + o)
            box.value = "Huit"; box.key = "8"             // reprend `leaving` (c'est son tour d'entrer)
            wait(10)
            compare(box.currentItem, leaving)
            verify(leaving.opacity >= o * 0.8, "opacité " + leaving.opacity + " après " + o)
            settle()
        }

        // `sequential` (le titre de l'accueil) : le nouveau texte reste invisible tant que l'ancien
        // s'efface, puis entre ; la durée totale ne change pas.
        function test_sequentialNeverOverlaps() {
            box.animated = true
            box.axis = "y"
            box.enterCurve = [0.32, 0.72, 0, 1, 1, 1]; box.exitCurve = [0.4, 0, 1, 1, 1, 1]
            box.exitDuration = 150
            box.sequential = true
            box.value = "Douze"; box.key = "12"
            wait(600)
            box.value = "Treize"; box.key = "13"
            wait(90)
            compare(box.currentItem.opacity, 0)
            verify(box.items[1 - box.front].opacity > 0)
            settle()
            compare(box.currentItem.value, "Treize")
            box.sequential = false
            box.enterCurve = null; box.exitCurve = null
            box.exitDuration = 400
        }

        // « Réduire les animations » : une course de 0 px est une course nulle (pas la course
        // automatique) ; le texte se fond sur place.
        function test_zeroDistanceStaysInPlace() {
            box.animated = true
            box.axis = "y"
            box.distance = 0
            box.value = "Dix"; box.key = "10"
            wait(100)
            compare(box.currentItem.y, 0)
            compare(box.items[1 - box.front].y, 0)
            settle()
            box.distance = -1
            box.value = "Onze"; box.key = "11"
            wait(60)
            verify(box.currentItem.y !== 0)               // (la course automatique glisse)
            settle()
        }

        // Une transition en cours, puis un remplacement sans animation : tout est posé.
        function test_immediateAfterInterruptedSwap() {
            box.animated = true
            box.axis = "y"
            box.value = "Cinq"; box.key = "5"
            wait(120)
            box.animated = false
            box.value = "Six"; box.key = "6"
            wait(50)
            compare(box.currentItem.value, "Six")
            compare(box.currentItem.y, 0)
            compare(box.currentItem.opacity, 1)
            compare(box.items[1 - box.front].opacity, 0)
            box.animated = true
        }
    }
}
