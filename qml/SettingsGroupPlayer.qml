// 设置 → 播放
import QtQuick
import HxUi
import HxMiteMite.App

SettingsSection {
    title: "播放"
    iconName: "play"
    order: 30

    SettingsGroup {
        SettingRow {
            title: "窗口贴合视频尺寸"
            text: "每个视频按它的尺寸开窗口 (最多占屏幕 90%), 像 mpv 和 IINA"
            ToggleSwitch { checked: App.fitWindowToVideo; onToggled: App.fitWindowToVideo = checked }
        }
        SettingRow {
            title: "再次打开正在播放的视频时从头播放"
            text: App.reopenFromStart ? "从文件管理器再打开它, 回到开头重新播放" : "从文件管理器再打开它, 窗口提到前面, 接着当前位置播放"
            ToggleSwitch { checked: App.reopenFromStart; onToggled: App.reopenFromStart = checked }
        }
        SettingRow {
            title: "开播时显示画质横幅"
            text: "杜比视界, HDR, 4K, 高帧率或补帧时, 开播在左上角提示一次"
            ToggleSwitch { checked: App.qualityBanner; onToggled: App.qualityBanner = checked }
        }
        SettingRow {
            id: holdRow
            readonly property var gears: [1.5, 2, 3, 4]
            title: "长按倍速"
            text: "按住 → 或长按画面时的临时倍速, 按住时 ↑↓ 换档, 松开恢复"
            SegmentedControl {
                size: "sm"
                model: holdRow.gears.map(g => g + "x")
                currentIndex: Math.max(0, holdRow.gears.indexOf(App.holdSpeed))
                onActivated: i => App.holdSpeed = holdRow.gears[i]
            }
        }
        SettingRow {
            title: "倍速沿用到下一个文件"
            text: "关: 每个文件从 1x 开始 (按番剧记住的倍速优先). 开: 换集保持当前倍速"
            ToggleSwitch { checked: App.keepSpeed; onToggled: App.keepSpeed = checked }
        }
    }
}
