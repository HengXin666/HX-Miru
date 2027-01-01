// 设置 → 隐私: whether 最近播放 records anything, and 清空播放历史 with the resume positions and thumbnails on request
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import HxUi
import HxMiteMite.App

SettingsSection {
    id: group
    title: "隐私"
    subtitle: "最近播放记下了什么, 以及怎么清掉; 只删记录, 不删视频"
    iconName: "shield"
    order: 50

    property bool alsoResume: false
    property bool alsoThumbnails: false
    readonly property int historyCount: shelf.count

    function clear() {
        const r = App.clearWatchData(alsoResume, alsoThumbnails);
        const parts = ["已清空播放历史 " + r.history + " 条"];
        if (alsoResume)
            parts.push("续播位置 " + r.resume + " 个");
        if (alsoThumbnails)
            parts.push("缩略图 " + r.thumbnails + " 张");
        shelf.refresh();
        const win = group.Window.window;
        if (!win)
            return;
        // only the history alone can come back: positions and thumbnails are gone for good
        if (!alsoResume && !alsoThumbnails && r.marks.length)
            win.toast(parts.join(", "), "success", 6000, "撤销", () => { shelf.restore(r.marks); });
        else
            win.toast(parts.join(", "), "success");
    }

    RecentShelf { id: shelf }
    onVisibleChanged: if (visible) shelf.refresh()

    Card {
        title: "播放历史"
        SettingRow {
            title: "记录播放历史"
            text: App.recordHistory ? "看过的视频按时间排进最近播放" : "看过的视频不进最近播放; 续播位置照常保存"
            ToggleSwitch { checked: App.recordHistory; onToggled: App.recordHistory = checked }
        }
    }
    Card {
        title: "清除"
        SettingRow {
            title: "同时清除续播位置"
            text: "所有视频下次都从头播放 (进度和 mpv 的 watch_later), 番剧的已看完标记也一起清掉"
            CheckBox { checked: group.alsoResume; onToggled: group.alsoResume = checked }
        }
        SettingRow {
            divider: true
            title: "同时清除缩略图缓存"
            text: "最近播放里这些视频的封面缩略图, 下次用到时重新生成; 悬停帧预览只在内存里, 关掉程序就没了"
            CheckBox { checked: group.alsoThumbnails; onToggled: group.alsoThumbnails = checked }
        }
        SettingRow {
            divider: true
            title: "清空播放历史"
            text: group.historyCount ? "最近播放里有 " + group.historyCount + " 条记录" : "最近播放是空的"
            Button {
                kind: "danger"
                size: "sm"
                iconName: "trash-2"
                text: "清空..."
                onClicked: confirm.open()
            }
        }
    }

    ConfirmDialog {
        id: confirm
        title: "清空播放历史?"
        text: (group.alsoResume || group.alsoThumbnails
               ? "会一起清掉" + [group.alsoResume ? "所有续播位置" : "", group.alsoThumbnails ? "这些视频的缩略图" : ""]
                     .filter(s => s).join("和") + ", 这部分不能撤销。"
               : "最近播放会变空, 刚清空时可以撤销。") + " 视频文件本身不会被删除。"
        confirmText: "清空"
        danger: true
        onAccepted: group.clear()
    }
}
