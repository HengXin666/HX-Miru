// 设置 → 番剧: show or hide the module, and its root
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

SettingsSection {
    title: "番剧"
    subtitle: "按目录整理的番剧架: 封面, 集数, 接着看"
    iconName: "library"
    order: 40

    Card {
        SettingRow {
            title: "显示番剧入口"
            text: "关掉后标题栏没有番剧按钮, 也不会当主页"
            ToggleSwitch { checked: App.animeEnabled; onToggled: App.animeEnabled = checked }
        }
        SettingRow {
            divider: true
            enabled: App.animeEnabled
            opacity: enabled ? 1 : 0.5
            title: "番剧目录"
            text: App.animeRoot || "还没设: 番剧不会当主页; 用不上可以不设"
            Button {
                size: "sm"
                iconName: "folder-open"
                text: App.animeRoot ? "更换" : "选择目录"
                onClicked: folderDialog.open()
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "选择番剧目录"
        currentFolder: App.animeRoot ? App.toUrl(App.animeRoot) : ""
        onAccepted: App.animeRoot = App.toLocalPath(selectedFolder)
    }
}
