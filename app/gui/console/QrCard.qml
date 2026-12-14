import QtQuick

// Un code QR sur sa carte blanche (marge de 4 modules). `rows` : des lignes de « 0 » / « 1 »
// (SystemStatus.qrRows).
Rectangle {
    id: root

    property var rows: []

    width: Theme.qrCard; height: width
    radius: Theme.qrRadius
    color: Theme.ink

    Canvas {
        anchors.fill: parent
        anchors.margins: Theme.qrQuiet
        readonly property var rows: root.rows
        onRowsChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var n = rows.length
            if (n === 0) return
            var cell = width / n
            ctx.fillStyle = Theme.inkOnLight
            for (var y = 0; y < n; y++)
                for (var x = 0; x < n; x++)
                    if (rows[y].charAt(x) === "1")
                        ctx.fillRect(Math.floor(x * cell), Math.floor(y * cell),
                                     Math.ceil(cell), Math.ceil(cell))
        }
    }
}
