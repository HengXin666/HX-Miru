// The popup of the bar's effect status: one row per effect with what mpv runs now (or why it does not), a switch
// and its choices; a pick is saved for the video's kind (anime vs other), as the settings page does, and shows on
// the OSD. 对比 under 画质增强 splits the picture into original and enhanced (C; X held shows the original).
// 设置… opens the settings at 画质与补帧.
import QtQuick
import QtQuick.Controls.Basic as B
import HxUi
import HxMiteMite.App
import "effects.js" as Fx

MediaPopup {
    id: popup
    required property var mpv
    required property string kind
    required property var osd
    signal settingsRequested()
    signal compareRequested()

    property int rev: 0 // bumped on every saved change, so the reads below follow it
    Connections { target: App; function onEffectChanged() { ++popup.rev; } function onSettingsChanged() { ++popup.rev; } }
    // rev is read for its value: qmlcachegen's AOT dropped a bare `popup.rev;` statement, and every binding calling
    // value() (the rows here, 右键菜单 / 命令面板 ticks) then stopped following saved changes. app_self_test checks it
    function value(key) {
        if (popup.rev < 0)
            return "";
        return key === "hwdec" ? App.hwdec : App.effectFor(kind, key);
    }
    function set(key, v) {
        if (key === "hwdec")
            App.hwdec = v;
        else
            App.setEffectFor(kind, key, v);
        const shown = key === "level" ? "画质增强  " + Fx.label("level", v) : Fx.title[key] + "  " + Fx.label(key, v);
        osd.show(shown, key === "audioFx" ? "audio-lines" : "sparkles");
    }
    // not toggle(): MediaPopup's toggle() opens and closes it (the bar button's click)
    function switchEffect(key, on) {
        if (key === "hwdec")
            set(key, on ? "auto-safe" : "no");
        else
            set(key, on ? App.effectLastOn(kind, key) : "off");
    }

    Column {
        width: 340
        spacing: 2
        Repeater {
            model: Fx.order
            delegate: Column {
                id: row
                required property string modelData
                readonly property string key: modelData
                readonly property var status: popup.mpv.effects.find(e => e.key === key)
                readonly property string current: popup.value(key)
                readonly property bool on: current !== "off" && current !== "no"
                readonly property bool usable: key !== "interpolation" || App.interpolationBuilt
                width: parent.width
                topPadding: Theme.space1
                bottomPadding: Theme.space1

                // the row is the switch: one click switches once. The ToggleSwitch only shows the state; a click on it
                // reached it and the row both and switched twice (the saved value then read the opposite of the switch)
                B.AbstractButton {
                    id: head
                    objectName: "effect-" + row.key
                    width: parent.width
                    height: 34
                    enabled: row.usable
                    hoverEnabled: true
                    Accessible.name: Fx.title[row.key] + " " + (row.status && row.status.state === "blocked" ? "未生效 " : "") + Fx.describe(row.status)
                    onClicked: popup.switchEffect(row.key, !row.on) // the keyboard
                    MouseArea {
                        anchors.fill: parent
                        z: 1
                        enabled: row.usable
                        onClicked: popup.switchEffect(row.key, !row.on)
                    }
                    background: Rectangle {
                        radius: Theme.radiusSm - 2
                        color: head.hovered ? Theme.mediaHover : "transparent"
                    }
                    contentItem: Item {
                        Rectangle {
                            id: dot
                            x: Theme.space3
                            anchors.verticalCenter: parent.verticalCenter
                            width: 8; height: 8; radius: 4
                            readonly property string st: row.status ? row.status.state : "off"
                            color: st === "on" ? Theme.success : st === "blocked" ? Theme.warning : "transparent"
                            border.width: st === "off" ? 1 : 0
                            border.color: Theme.mediaInkMuted
                        }
                        Text {
                            id: name
                            anchors.left: dot.right
                            anchors.leftMargin: Theme.space2
                            anchors.verticalCenter: parent.verticalCenter
                            width: 64
                            text: Fx.title[row.key]
                            color: Theme.mediaInk
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.Medium
                        }
                        Text {
                            anchors.left: name.right
                            anchors.right: toggle.left
                            anchors.rightMargin: Theme.space2
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.usable ? Fx.describe(row.status) : "此版本不含补帧"
                            color: row.status && row.status.state === "blocked" ? Theme.warning : Theme.mediaInkMuted
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        ToggleSwitch {
                            id: toggle
                            objectName: "switch-" + row.key
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.space2
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: row.usable
                            checkable: false
                            focusPolicy: Qt.NoFocus
                            checked: row.on
                        }
                    }
                }
                // the choices; a pick while off turns it on with that choice
                Row {
                    visible: row.usable
                    leftPadding: Theme.space3 + 8 // the choices' text lines up under the name
                    spacing: 0
                    Repeater {
                        model: Fx.choices[row.key]
                        MediaTextButton {
                            required property var modelData
                            height: 26
                            fontSize: Theme.fontSmall
                            text: modelData.text
                            active: row.on && row.current === modelData.value
                            onClicked: popup.set(row.key, modelData.value)
                        }
                    }
                    Item { visible: row.key === "enhance" && row.current === "anime"; width: Theme.space3; height: 1 }
                    Repeater {
                        model: row.key === "enhance" && row.current === "anime" ? Fx.choices.level : []
                        MediaTextButton {
                            required property var modelData
                            height: 26
                            fontSize: Theme.fontSmall
                            text: "强度" + modelData.text
                            active: popup.value("level") === modelData.value
                            onClicked: popup.set("level", modelData.value)
                        }
                    }
                }
                // 对比 under 画质增强: the picture split at a line into original and enhanced
                Row {
                    visible: row.key === "enhance"
                    leftPadding: Theme.space3 + 8
                    spacing: Theme.space2
                    MediaTextButton {
                        height: 26
                        fontSize: Theme.fontSmall
                        text: "对比 (C)"
                        active: popup.mpv.compare
                        onClicked: popup.compareRequested()
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "拖动竖线比较, 按住 X 看原画"
                        color: Theme.mediaInkMuted
                        font.pixelSize: Theme.fontSmall
                    }
                }
            }
        }
        MediaTextButton {
            anchors.right: parent.right
            height: 28
            fontSize: Theme.fontSmall
            text: "更多设置…"
            onClicked: { popup.close(); popup.settingsRequested(); }
        }
    }
}
