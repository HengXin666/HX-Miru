// 设置 → 播放
import QtQuick
import HxUi
import HxMiteMite.App

SettingsSection {
    title: "播放"
    iconName: "play"
    order: 30

    Card {
        SettingRow {
            title: "窗口贴合视频尺寸"
            text: "每个视频按它的尺寸开窗口 (最多占屏幕 90%), 像 mpv 和 IINA"
            ToggleSwitch { checked: App.fitWindowToVideo; onToggled: App.fitWindowToVideo = checked }
        }
    }
}
