// 设置 → 字幕与音轨: subtitle size and position for every video (the player's G / R keys change the same values),
// where external subtitle and audio files are picked up, and 按番剧记住 with a way to forget it
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

SettingsSection {
    id: group
    title: "字幕与音轨"
    subtitle: "字幕大小和位置对所有视频生效; 延迟跟着视频走, 播放时在底栏设置里精调"
    iconName: "captions"
    order: 31

    SeriesMemory { id: memory }

    component Stepper: RowLayout {
        id: stepper
        property string value
        signal step(int dir)
        spacing: Theme.space2
        Button { size: "sm"; iconName: "minus"; tip: "减小"; onClicked: stepper.step(-1) }
        Text {
            Layout.preferredWidth: 72
            horizontalAlignment: Text.AlignHCenter
            text: stepper.value
            color: Theme.foreground
            font.pixelSize: Theme.fontBody
            font.features: { "tnum": 1 }
        }
        Button { size: "sm"; iconName: "plus"; tip: "增大"; onClicked: stepper.step(1) }
    }

    Card {
        title: "字幕样式"
        SettingRow {
            title: "字号"
            text: "ASS 特效字幕一起缩放; 播放时 G 放大, Shift+G 缩小"
            Stepper {
                value: Math.round(App.subtitleScale * 100) + "%"
                onStep: dir => App.subtitleScale = App.subtitleScale + dir * 0.1
            }
        }
        SettingRow {
            divider: true
            title: "垂直位置"
            text: "按画面高度的百分比上移; 底栏出现时字幕仍会再让开它. 播放时 R 上移, Shift+R 下移"
            Stepper {
                value: App.subtitleOffset === 0 ? "默认" : (App.subtitleOffset > 0 ? "上移 " : "下移 ") + Math.abs(App.subtitleOffset) + "%"
                onStep: dir => App.subtitleOffset = App.subtitleOffset + dir
            }
        }
        SettingRow {
            divider: true
            title: "复位"
            text: "字号 100%, 位置默认; 播放中按 Shift+Backspace 连当前视频的字幕延迟一起复位"
            Button {
                text: "复位"
                iconName: "rotate-ccw"
                enabled: Math.abs(App.subtitleScale - 1) > 0.001 || App.subtitleOffset !== 0
                onClicked: { App.subtitleScale = 1; App.subtitleOffset = 0; }
            }
        }
    }
    Card {
        title: "外挂字幕与音轨"
        SettingRow {
            title: "自动加载"
            text: "同目录和 Subs / 字幕 / SC / TC 子目录里, 名字相同或集数相同的字幕和 .mka 音轨随视频一起加载; "
                + ".sc / .tc / .chs / .cht / .jp / [简日] 这类后缀显示成 简体 / 繁体 / 日文 / 简日双语. "
                + "也可以把字幕或音轨文件拖进播放窗口"
        }
    }
    Card {
        title: "按番剧记住"
        SettingRow {
            title: "记住每部番的音轨和字幕"
            text: "在一集里换过的音轨语言, 字幕轨, 字幕延迟, 音量和倍速, 同一文件夹的下一集打开时自动套用"
            ToggleSwitch { checked: App.rememberSeries; onToggled: App.rememberSeries = checked }
        }
        SettingRow {
            divider: true
            title: "清除记住的设置"
            text: "所有番剧回到默认的音轨和字幕; 正在播放的这一集不受影响"
            Button {
                text: "清除"
                kind: "danger"
                onClicked: {
                    const n = memory.forgetAll();
                    const win = group.Window.window;
                    if (win)
                        win.toast(n ? "已清除 " + n + " 部番剧记住的设置" : "没有记住的设置", "success");
                }
            }
        }
    }
}
