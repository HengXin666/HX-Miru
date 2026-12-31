// 设置 → 看图
import QtQuick
import HxUi
import HxMiteMite.App

SettingsSection {
    title: "看图"
    iconName: "image"
    order: 20

    Card {
        SettingRow {
            title: "滚轮翻页"
            text: "关掉时滚轮缩放; 开着时 Ctrl+滚轮缩放"
            ToggleSwitch { checked: App.wheelNavigates; onToggled: App.wheelNavigates = checked }
        }
        SettingRow {
            divider: true
            title: "到头后循环"
            text: "最后一张再往后回到第一张"
            ToggleSwitch { checked: App.wrapAround; onToggled: App.wrapAround = checked }
        }
    }
}
