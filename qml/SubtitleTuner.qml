// 字幕 rows of the player's settings popup: delay in 50 ms steps (the keys step 100 ms), size and position with
// their current values, 复位, and 加载外挂音轨…; every change goes through PlayerTracks so it shows on the OSD and is
// remembered like a key press.
import QtQuick
import HxUi
import HxMiteMite.App

Column {
    id: root
    required property var tracks // PlayerTracks
    readonly property var mpv: tracks.mpv
    // the action's first key as the user bound it (设置 → 快捷键), "" when unbound; reads keymap so tips follow changes
    function key(id) {
        const k = Actions.keymap[id];
        return k && k.length ? Actions.keyText(k[0]) : "";
    }
    function tip(text, id, suffix) {
        const k = key(id);
        return k ? text + " (" + k + (suffix || "") + ")" : text;
    }
    spacing: 0
    width: 220

    Text {
        width: parent.width
        height: 26
        leftPadding: Theme.space3
        verticalAlignment: Text.AlignVCenter
        text: "字幕"
        color: Theme.mediaInkMuted
        font.pixelSize: Theme.fontCaption
    }
    Stepper {
        label: "延迟"
        value: Math.abs(root.mpv.subtitleDelay) < 0.0005 ? "0 秒"
             : (root.mpv.subtitleDelay > 0 ? "+" : "−") + root.tracks.seconds(Math.abs(root.mpv.subtitleDelay)) + " 秒"
        lessTip: root.tip("提前 50 ms", "player.subDelayEarlier", " 每次 100 ms")
        moreTip: root.tip("延后 50 ms", "player.subDelayLater", " 每次 100 ms")
        onStep: dir => root.tracks.adjustDelay(dir * 0.05)
    }
    Stepper {
        label: "字号"
        value: Math.round(App.subtitleScale * 100) + "%"
        lessTip: root.tip("缩小", "player.subSmaller")
        moreTip: root.tip("放大", "player.subBigger")
        onStep: dir => root.tracks.adjustScale(dir * 0.1)
    }
    Stepper {
        label: "位置"
        value: App.subtitleOffset === 0 ? "默认" : (App.subtitleOffset > 0 ? "上移 " : "下移 ") + Math.abs(App.subtitleOffset) + "%"
        lessTip: root.tip("下移", "player.subDown")
        moreTip: root.tip("上移", "player.subUp")
        onStep: dir => root.tracks.adjustOffset(dir)
    }
    MediaOptionList {
        align: Text.AlignLeft
        minWidth: root.width
        model: [{ text: root.tip("字幕复位", "player.subReset"), value: "reset" }, { text: "加载外挂音轨…", value: "audio" }]
        current: ""
        onPicked: v => v === "reset" ? root.tracks.resetSubtitles() : root.tracks.openAudioDialog()
    }

    component Stepper: Item {
        id: stepper
        property string label
        property string value
        property string lessTip
        property string moreTip
        signal step(int dir)
        width: root.width
        height: 30
        Text {
            anchors.left: parent.left
            anchors.leftMargin: Theme.space3
            anchors.verticalCenter: parent.verticalCenter
            text: stepper.label
            color: Theme.mediaInk
            font.pixelSize: Theme.fontBody
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: Theme.space2
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space1
            GlyphButton { iconName: "minus"; size: 16; color: Theme.mediaInk; tip: stepper.lessTip; onClicked: stepper.step(-1) }
            Text {
                width: 76
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignHCenter
                text: stepper.value
                color: Theme.mediaInk
                font.pixelSize: Theme.fontBody
                font.features: { "tnum": 1 }
            }
            GlyphButton { iconName: "plus"; size: 16; color: Theme.mediaInk; tip: stepper.moreTip; onClicked: stepper.step(1) }
        }
    }
}
