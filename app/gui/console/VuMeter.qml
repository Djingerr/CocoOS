import QtQuick

// Le niveau du micro (Réglages › Micro, docs/design/micro/SPEC.md §8) : un libellé, la valeur et
// l'état, d'une seule couleur avec les segments allumés ; le trait de crête, la zone idéale. `mic` :
// MicController. Le niveau change à 30 Hz au plus : rien d'autre ne se recalcule.
Item {
    id: root

    property var mic: null
    property string label: ""
    readonly property bool muted: mic ? mic.muted : false
    readonly property real levelDb: mic ? mic.levelDb : Theme.micFloorDb
    readonly property real peakDb: mic ? mic.peakDb : Theme.micFloorDb
    readonly property int state_: muted || !mic ? 0 : mic.levelState
    readonly property color tone: [Theme.micSilent, Theme.ink2, Theme.ok, Theme.fair, Theme.poor][state_]
    readonly property string stateLabel: muted ? qsTr("Micro coupé")
        : [qsTr("Silence"), qsTr("Trop faible"), qsTr("Bon niveau"), qsTr("Fort"), qsTr("Trop fort · baissez le volume")][state_]
    readonly property string dbLabel: {
        if (state_ === 0) return "—"
        var db = Math.round(levelDb)
        return db === 0 ? "0 dB" : "−" + Math.abs(db) + " dB"
    }
    readonly property int lit: muted ? 0 : Math.round((levelDb + Theme.micScaleDb) / Theme.micScaleDb * Theme.micSegments)
    // Toute la largeur de la carte, comme la valeur et le curseur du volume au-dessous : les segments
    // s'élargissent (16:9) ou rétrécissent (4:3), la zone idéale et la crête suivent `scaleWidth`.
    readonly property real scaleWidth: Math.max(0, width - 2 * Theme.setMicPadH)
    readonly property real segmentWidth: (scaleWidth - (Theme.micSegments - 1) * Theme.micSegmentGap) / Theme.micSegments

    Text {
        x: Theme.setMicPadH; y: Theme.setMicLabelTop
        text: root.label
        color: Theme.ink
        font.family: Theme.fontUi; font.pixelSize: Theme.setMicLabelSize; font.weight: Font.Medium
    }
    Row {
        anchors.right: parent.right; anchors.rightMargin: Theme.setMicPadH
        y: Theme.setMicLabelTop
        spacing: Theme.setMicValueGap
        Text {
            anchors.baseline: stateText.baseline
            text: root.dbLabel
            color: root.tone
            font.family: Theme.fontUi; font.pixelSize: Theme.setMicValueSize; font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
        Text {
            id: stateText
            text: root.stateLabel
            color: root.tone
            font.family: Theme.fontUi; font.pixelSize: Theme.setMicStateSize; font.weight: Font.DemiBold
        }
    }
    Item {
        x: Theme.setMicPadH; y: Theme.setMicMeterTop
        width: root.scaleWidth; height: Theme.micSegmentHeight
        opacity: root.muted ? Theme.micMutedOpacity : 1
        Row {
            spacing: Theme.micSegmentGap
            Repeater {
                model: Theme.micSegments
                Rectangle {
                    required property int index
                    width: root.segmentWidth; height: Theme.micSegmentHeight
                    radius: Theme.micSegmentRadius
                    color: index < root.lit ? root.tone : Theme.micSegmentOff
                }
            }
        }
        Rectangle {
            visible: !root.muted && root.peakDb > -Theme.micScaleDb
            x: (root.peakDb + Theme.micScaleDb) / Theme.micScaleDb * root.scaleWidth - width / 2
            y: -Theme.micPeakOverhang
            width: Theme.micPeakWidth; height: Theme.micSegmentHeight + 2 * Theme.micPeakOverhang
            radius: width / 2
            color: Theme.ink
        }
    }
    // La zone idéale, de −24 à −9 dB.
    Item {
        x: Theme.setMicPadH + (Theme.micScaleDb + Theme.micGoodDb) / Theme.micScaleDb * root.scaleWidth
        y: Theme.setMicMeterTop + Theme.micSegmentHeight + Theme.setMicZoneGap
        width: (Theme.micLoudDb - Theme.micGoodDb) / Theme.micScaleDb * root.scaleWidth
        height: Theme.setMicZoneHeight
        Rectangle {
            width: parent.width; height: Theme.setMicZoneHook
            color: "transparent"
            border.width: Theme.setMicZoneStroke; border.pixelAligned: false; border.color: Theme.micFocusRing
            bottomLeftRadius: Theme.setMicZoneRadius; bottomRightRadius: Theme.setMicZoneRadius
            // (le trait du haut, masqué : une accolade ouverte)
            Rectangle {
                x: Theme.setMicZoneStroke; width: parent.width - 2 * Theme.setMicZoneStroke
                height: Theme.setMicZoneStroke; color: Theme.setMicRowFill
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.setMicZoneHook + Theme.setMicZoneLabelGap
            text: qsTr("zone idéale")
            color: Theme.ink2
            font.family: Theme.fontUi; font.pixelSize: Theme.setMicZoneSize; font.weight: Font.DemiBold
        }
    }
}
