// 最近播放: videos from the watch progress, newest first. Entries can be taken out one by one (the × on hover, the
// context menu, Delete), several at once (选择: ticks, Shift / Ctrl, Ctrl+A) or all (清空, asked first); each
// removal can be undone from the toast. Only the record goes: the video and its resume position stay.
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

FocusScope {
    id: pane
    required property var host
    property alias shelf: shelf
    property alias grid: grid
    property alias confirmClear: confirmClear
    property bool selecting: false
    readonly property bool active: visible
    signal playRequested(string path)
    signal folderRequested(string path)

    function refresh() { shelf.refresh(); }
    function closePopups() { menu.close(); confirmClear.close(); }
    // rows: model rows to take out; undo puts them back where they were
    function removeRows(rows) {
        if (!rows.length)
            return;
        const marks = shelf.remove(rows);
        if (!marks.length)
            return;
        if (!shelf.count)
            selecting = false;
        host.toast("已从最近播放移除 " + marks.length + " 条, 视频文件没动", "info", 6000, "撤销", () => shelf.restore(marks));
    }
    function removeSelected() { removeRows(grid.selection.slice()); }
    function clearAll() {
        const marks = shelf.clear();
        selecting = false;
        if (marks.length)
            host.toast("已清空最近播放 (" + marks.length + " 条)", "info", 6000, "撤销", () => shelf.restore(marks));
    }
    onSelectingChanged: if (!selecting) grid.clearSelection()
    onVisibleChanged: if (!visible) selecting = false

    RecentShelf { id: shelf }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space3
            Layout.leftMargin: Theme.space4
            spacing: Theme.space2
            Text {
                text: pane.selecting ? "已选 " + grid.selectionCount + " 个" : "最近播放"
                color: Theme.foreground
                font.pixelSize: Theme.fontLarge
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space2
                text: pane.selecting ? "单击勾选, Shift 连选, Ctrl+A 全选" : shelf.count ? shelf.count + " 个" : ""
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSmall
            }
            Button {
                kind: "ghost"
                size: "sm"
                iconName: "folder-open"
                text: "打开所在文件夹"
                visible: !pane.selecting && grid.currentIndex >= 0 && shelf.count > 0
                onClicked: pane.folderRequested(shelf.get(grid.currentIndex).folder)
            }
            Button {
                kind: "ghost"
                size: "sm"
                iconName: "check"
                text: grid.selectionCount === shelf.count ? "全不选" : "全选"
                visible: pane.selecting
                onClicked: grid.selectionCount === shelf.count ? grid.clearSelection() : grid.selectAll()
            }
            Button {
                kind: "danger"
                size: "sm"
                iconName: "trash-2"
                text: "删除"
                visible: pane.selecting
                enabled: grid.selectionCount > 0
                onClicked: pane.removeSelected()
            }
            Button {
                kind: pane.selecting ? "primary" : "secondary"
                size: "sm"
                iconName: pane.selecting ? "" : "check"
                text: pane.selecting ? "完成" : "选择"
                visible: shelf.count > 0
                onClicked: pane.selecting = !pane.selecting
            }
            Button {
                kind: "ghost"
                size: "sm"
                iconName: "trash-2"
                text: "清空"
                visible: !pane.selecting && shelf.count > 0
                onClicked: confirmClear.open()
            }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        ThumbnailGrid {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            leftMargin: Theme.space3
            rightMargin: Theme.space3
            topMargin: Theme.space3
            visible: shelf.count > 0
            cellSize: 220
            aspect: 0.5625
            showSubtitles: true
            model: shelf
            checkMode: pane.selecting
            cellActionIcon: pane.selecting ? "" : "x"
            cellActionTip: "从最近播放中删除"
            onCellActionTriggered: i => pane.removeRows([i])
            onActivated: i => pane.playRequested(shelf.get(i).path)
            onContextRequested: (i, x, y) => {
                if (i < 0)
                    return;
                // on a ticked cell the menu acts on every tick, else on that cell alone
                const rows = isSelected(i) && selectionCount > 1 ? selection.slice() : [i];
                menu.rows = rows;
                menu.model = [
                    { id: "play", text: "播放", icon: "play", shortcut: "Enter", enabled: rows.length === 1 },
                    { id: "folder", text: "打开所在文件夹", icon: "folder-open", enabled: rows.length === 1 },
                    { separator: true },
                    { id: "remove", text: rows.length > 1 ? "从最近播放中删除 " + rows.length + " 条" : "从最近播放中删除",
                      icon: "x", shortcut: "Delete", danger: true }
                ];
                menu.popup(grid, x, y);
            }
        }
        Item { // a nested layout does not stretch: centre the placeholder in a filler
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: shelf.count === 0
            EmptyState {
                anchors.centerIn: parent
                iconName: "clock"
                title: "还没有播放记录"
                text: App.recordHistory ? "看过的视频会按时间排在这里, 接着上次的位置播"
                                        : "设置里关掉了记录播放历史, 看过的视频不会出现在这里"
                actionText: "打开文件夹"
                actionIcon: "folder-open"
                onAction: pane.folderRequested(App.homeDir())
            }
        }
    }

    Menu {
        id: menu
        property var rows: []
        onTriggered: id => {
            const row = rows[0];
            if (id === "play")
                pane.playRequested(shelf.get(row).path);
            else if (id === "folder")
                pane.folderRequested(shelf.get(row).folder);
            else if (id === "remove")
                pane.removeRows(rows);
        }
    }
    ConfirmDialog {
        id: confirmClear
        title: "清空最近播放?"
        text: shelf.count + " 条记录会从这里移除。视频文件和续播位置都不动, 刚清空时可以撤销。"
        confirmText: "清空"
        danger: true
        onAccepted: pane.clearAll()
    }

    AppAction {
        actionId: "recent.remove"; title: "从最近播放移除"; iconName: "x"; group: "最近播放"; scopes: ["recent"]; defaultKeys: ["Del"]
        enabled: pane.active && shelf.count > 0
        onActivated: grid.selectionCount ? pane.removeSelected() : pane.removeRows(grid.currentIndex >= 0 ? [grid.currentIndex] : [])
    }
    // one Esc for the page: ends 选择 first, then leaves fullscreen
    AppAction {
        actionId: "recent.escape"; title: "退出选择 / 退出全屏"; group: "最近播放"; scopes: ["recent"]; defaultKeys: ["Esc"]
        enabled: pane.active && ((pane.selecting && !confirmClear.opened) || pane.host.fullscreen)
        onActivated: pane.selecting && !confirmClear.opened ? pane.selecting = false : pane.host.showNormal()
    }
}
