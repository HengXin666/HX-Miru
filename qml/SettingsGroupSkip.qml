// 设置 → 片头片尾: what the player does in an intro or outro, per kind (Jellyfin's media segment actions)
import QtQuick
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

SettingsSection {
    id: section
    title: "片头片尾"
    iconName: "skip-forward"
    order: 35

    readonly property var modes: ["skip", "ask", "off"]
    readonly property var modeTexts: ["自动跳过", "询问", "不处理"]

    SettingsGroup {
        SettingRow {
            title: "片头"
            text: "章节名是 OP, Opening, 片头等, 或在播放器设置里给本番标过片头。询问: 右下角显示「跳过片头」"
            SegmentedControl {
                model: section.modeTexts
                currentIndex: section.modes.indexOf(SkipStore.introMode)
                onActivated: i => SkipStore.introMode = section.modes[i]
            }
        }
        SettingRow {
            title: "片尾"
            text: "章节名是 ED, Ending, Credits, 片尾等, 或标过片尾。跳过结尾的片尾时直接放下一集"
            SegmentedControl {
                model: section.modeTexts
                currentIndex: section.modes.indexOf(SkipStore.outroMode)
                onActivated: i => SkipStore.outroMode = section.modes[i]
            }
        }
    }
}
