import QtQuick
import "../../../../app/gui/console"

// Le conteneur réel sur une image produite par streammenu-shot page=mic-preview.
Item {
    property var args: ({})
    MicUiPreview {
        anchors.fill: parent
        renderer: function(state) { return parent.args.image || "" }
        Component.onCompleted: { open(); scene = Number(parent.args.scene || 0); refresh() }
    }
}
