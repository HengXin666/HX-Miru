// 长按倍速's hint: a pill at the top centre while a held → or long press plays faster, as on Bilibili
import QtQuick
import HxUi

Rectangle {
    id: hint
    property real speed: 2
    property bool shown: false
    visible: shown
    width: row.implicitWidth + Theme.space3 * 2
    height: row.implicitHeight + Theme.space1 * 2
    radius: height / 2
    color: "#99000000"
    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.space2
        Icon { name: "gauge"; size: 14; color: "white"; anchors.verticalCenter: parent.verticalCenter }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: hint.speed + "x 倍速中"
            color: "white"
            font.pixelSize: Theme.fontSmall
            font.weight: Font.Medium
            font.features: { "tnum": 1 }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "↑↓ 换档"
            color: "#ccffffff"
            font.pixelSize: Theme.fontSmall
        }
    }
}
