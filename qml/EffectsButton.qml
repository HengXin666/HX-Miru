// The player bar's effect status: 补帧 增强 硬解 音效, each lit by what mpv really runs (MpvItem.effects): a green
// dot when it is in use, amber when it is asked for but not running, dim when off. A click opens EffectsPopup.
import QtQuick
import QtQuick.Controls.Basic as B
import HxUi
import "effects.js" as Fx

B.AbstractButton {
    id: root
    property var effects: [] // MpvItem.effects
    property bool active: false
    readonly property bool lit: active || hovered || pressed

    function stateOf(key) {
        const s = effects.find(e => e.key === key);
        return s ? s.state : "off";
    }

    implicitWidth: row.implicitWidth + 2 * Theme.space2
    implicitHeight: 32
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.name: Fx.order.map(k => { const s = effects.find(e => e.key === k); return Fx.short[k] + " " + (s && s.state === "blocked" ? "未生效 " : "") + Fx.describe(s); }).join(", ")

    background: Item { FocusRing { shown: root.visualFocus; radius: Theme.radiusSm } }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: Theme.space2
            Repeater {
                model: Fx.order
                Row {
                    id: chip
                    required property string modelData
                    readonly property string st: root.stateOf(modelData)
                    spacing: 3
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 6; height: 6; radius: 3
                        color: chip.st === "on" ? Theme.success : chip.st === "blocked" ? Theme.warning : "transparent"
                        border.width: chip.st === "off" ? 1 : 0
                        border.color: Theme.mediaInkMuted
                    }
                    Text {
                        text: Fx.short[chip.modelData]
                        color: root.lit ? Theme.brand : chip.st === "off" ? Theme.mediaInkMuted : Theme.mediaInk
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }
                }
            }
        }
    }
}
