// 设置 → 通用: 主页 (bare launch and the home button) and theme
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

SettingsSection {
    id: group
    title: "通用"
    subtitle: "打开 HX-MiteMite 时先看到什么"
    iconName: "settings"
    order: 10

    readonly property var pages: [
        { key: "folder", text: "文件夹浏览", icon: "folder" },
        { key: "recent", text: "最近播放", icon: "clock" },
        { key: "anime", text: "番剧", icon: "library" }
    ]

    Card {
        title: "主页"
        SettingRow {
            title: "启动和返回主页时打开"
            text: App.homePage === "anime" && !App.animeReady
                  ? "番剧未启用或还没设目录, 先打开文件夹浏览" : "不带文件启动, 或点标题栏的主页 (Alt+Home)"
            SegmentedControl {
                size: "sm"
                model: group.pages
                currentIndex: group.pages.findIndex(p => p.key === App.homePage)
                onActivated: i => App.homePage = group.pages[i].key
            }
        }
        SettingRow {
            divider: true
            title: "文件夹浏览打开"
            text: App.homeFolder || "上次打开的文件夹"
            Button {
                kind: "ghost"
                size: "sm"
                text: "用上次的"
                visible: App.homeFolder !== ""
                onClicked: App.homeFolder = ""
            }
            Button {
                size: "sm"
                iconName: "folder-open"
                text: "固定文件夹"
                onClicked: folderDialog.open()
            }
        }
        SettingRow {
            divider: true
            title: "从播放页返回"
            text: "回到视频所在的文件夹; 从番剧或最近播放点开的, 回到那里"
        }
    }
    Card {
        title: "外观"
        SettingRow {
            title: "主题"
            SegmentedControl {
                size: "sm"
                model: [{ text: "暗色", icon: "moon" }, { text: "亮色", icon: "sun" }]
                currentIndex: App.theme === "light" ? 1 : 0
                onActivated: i => App.theme = i === 1 ? "light" : "dark"
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "文件夹浏览打开"
        currentFolder: App.toUrl(App.homeDir())
        onAccepted: App.homeFolder = App.toLocalPath(selectedFolder)
    }
}
