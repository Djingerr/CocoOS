import QtQuick

// La place d'un grand écran dans l'ordre d'affichage. Fermé (`guest.present` faux), il en sort, et de la fenêtre avec : à
// chaque cran du carrousel, Qt reparcourt tous les éléments de la fenêtre, même cachés, et ces écrans en étaient les deux
// tiers. Il reste fabriqué : il s'ouvre sans attendre.
Item {
    id: root
    required property Item guest
    anchors.fill: parent
    Binding { target: root.guest; property: "parent"; value: root.guest.present ? root : null }
}
