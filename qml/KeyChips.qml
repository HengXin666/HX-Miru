// An action's keys as small key caps, e.g. [Ctrl+Shift+P] [Ctrl+K]; max caps shown, then "+n"
import QtQuick
import HxUi
import HxMiteMite.App

Row {
    id: chips
    property var keys: []
    property int max: 2
    spacing: Theme.space1
    Repeater {
        model: chips.keys.slice(0, chips.max)
        Rectangle {
            required property string modelData
            width: cap.implicitWidth + Theme.space2 * 2
            height: 22
            radius: Theme.radiusSm / 2
            color: Theme.muted
            border.color: Theme.border
            Text {
                id: cap
                anchors.centerIn: parent
                text: Actions.keyText(parent.modelData)
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSmall
                font.family: Theme.fontMono
            }
        }
    }
    Text {
        visible: chips.keys.length > chips.max
        anchors.verticalCenter: parent.verticalCenter
        text: "+" + (chips.keys.length - chips.max)
        color: Theme.textFaint
        font.pixelSize: Theme.fontSmall
    }
}
