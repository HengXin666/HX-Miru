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
        SettingRow {
            title: "开播时显示画质横幅"
            text: "杜比视界, HDR, 4K, 高帧率或补帧时, 开播在左上角提示一次"
            ToggleSwitch { checked: App.qualityBanner; onToggled: App.qualityBanner = checked }
        }
    }
}
