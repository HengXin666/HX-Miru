// 设置 → 更新: this build (version, commit, date), 检查更新 and the AppImage swap (HX-UI-Qt UpdateStatus), when and how
// often to check, 自动下载, and the Releases as 更新日志 or 版本对比. Updater and ReleaseNotes come from main.cpp.
// A build that is not the installed AppImage (a source build) only shows the notes.
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

SettingsSection {
    id: group
    title: "更新"
    description: "检查新版本, 看每个版本改了什么"
    iconName: "download"
    order: 90

    property int tab: 0 // 0 更新日志, 1 版本对比
    readonly property bool installable: Updater.supported
    readonly property var intervals: [
        { text: "每次启动", hours: 0 },
        { text: "每天", hours: 24 },
        { text: "每周", hours: 168 }
    ]

    SettingsGroup {
        title: "版本"
        visible: true // UpdateStatus is not a SettingRow: always shown with its section
        UpdateStatus {
            updater: Updater // its currentVersion is MITEMITE_VERSION (main.cpp)
        }
        Text {
            Layout.fillWidth: true
            Layout.bottomMargin: Theme.space3
            text: "提交 " + MiteMiteBuild.commit + " · 构建于 " + MiteMiteBuild.date
                  + (group.installable ? "" : " · 开发构建 (不是安装的 AppImage), 只能看更新日志")
            color: Theme.textFaint
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
        }
    }
    SettingsGroup {
        title: "自动更新"
        description: group.installable ? "新版下载并校验后在顶部提示, 重启由你决定; 旧版本保留 3 个, 视频和设置不受影响"
                                    : "开发构建不会被替换; 用安装的 AppImage 打开时这些设置才生效"
        SettingRow {
            title: "启动后自动检查"
            text: "打开 HX-MiteMite 一会儿后在后台检查一次"
            ToggleSwitch {
                enabled: group.installable
                checked: Updater.autoCheck
                onToggled: Updater.autoCheck = checked
            }
        }
        SettingRow {
            title: "检查频率"
            SegmentedControl {
                size: "sm"
                enabled: group.installable && Updater.autoCheck
                model: group.intervals.map(i => i.text)
                currentIndex: Math.max(0, group.intervals.findIndex(i => i.hours === Updater.checkIntervalHours))
                onActivated: i => Updater.checkIntervalHours = group.intervals[i].hours
            }
        }
        SettingRow {
            title: "自动下载"
            text: "发现新版就下载并校验, 下次启动生效; 不会自己重启"
            ToggleSwitch {
                enabled: group.installable
                checked: Updater.autoInstall
                onToggled: Updater.autoInstall = checked
            }
        }
    }
    SettingsGroup {
        title: group.tab === 0 ? "更新日志" : "版本对比"
        description: group.tab === 0 ? "每个版本的改动, 最新的在上面"
                                  : "两个版本之间的全部改动, 按类型合并; 默认从当前版本到最新"
        SettingRow {
            title: "显示"
            property string keywords: "更新日志 版本对比 changelog"
            SegmentedControl {
                size: "sm"
                model: [{ text: "更新日志", icon: "file-text" }, { text: "版本对比", icon: "list" }]
                currentIndex: group.tab
                onActivated: i => group.tab = i
            }
        }
        Loader {
            Layout.fillWidth: true
            Layout.margins: Theme.space3
            active: group.visible // the notes are fetched when this page is first shown, not at every start
            sourceComponent: group.tab === 0 ? notesView : compareView
        }
    }

    Component { id: notesView; ReleaseNotesView { notes: ReleaseNotes; limit: 30 } }
    Component { id: compareView; ReleaseCompareView { notes: ReleaseNotes } }
}
