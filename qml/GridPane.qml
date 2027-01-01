// The folder as a thumbnail grid: subfolders first, then images and videos; filter chips, multi-select, open,
// up to the parent (Backspace, Alt+Up, the mouse back button), move to trash, 分类
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

FocusScope {
    id: pane
    required property var host
    required property DirModel dirModel
    required property var mediaModel
    property bool active: visible
    property alias grid: grid
    signal openRequested(string path)
    signal upRequested()
    signal classifyRequested()

    // selects p's cell, now or once the folder's listing is in; empty: the first cell
    property string pendingFocus
    function focusPath(p) {
        grid.forceActiveFocus();
        if (dirModel.loading || dirModel.count === 0) {
            pendingFocus = p || " ";
            return;
        }
        pendingFocus = "";
        const r = p ? dirModel.indexOfPath(p) : 0;
        if (r >= 0 && r < dirModel.count) {
            grid.select(r, 0);
            grid.positionViewAtIndex(r, GridView.Contain);
        }
    }
    Connections {
        target: pane.dirModel
        function onLoaded() { if (pane.pendingFocus) pane.focusPath(pane.pendingFocus.trim()); }
    }
    function trashSelected() {
        const paths = grid.selection.map(r => dirModel.pathAt(r));
        const tokens = [];
        let failed = 0;
        for (const p of paths) {
            const r = App.trash(p);
            if (r.ok) tokens.push(r.token); else ++failed;
        }
        grid.clearSelection();
        if (tokens.length)
            host.toast("已移到回收站: " + tokens.length + " 个文件", "info", 6000, "撤销", () => tokens.forEach(t => App.restore(t)));
        if (failed)
            host.toast(failed + " 个文件无法移到回收站", "error");
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space3
            Layout.leftMargin: Theme.space4
            spacing: Theme.space2
            SegmentedControl {
                size: "sm"
                model: ["全部", "图片", "视频"]
                currentIndex: pane.dirModel.filter
                onActivated: i => pane.dirModel.filter = i
            }
            Text {
                Layout.leftMargin: Theme.space2
                text: grid.selectionCount > 1 ? "已选 " + grid.selectionCount + " / " + pane.dirModel.count : pane.dirModel.count + " 项"
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSmall
            }
            Item { Layout.fillWidth: true }
            Button {
                visible: grid.selectionCount > 0
                kind: "ghost"
                size: "sm"
                iconName: "trash-2"
                text: "移到回收站"
                tip: "Del"
                onClicked: pane.trashSelected()
            }
            Button {
                kind: "secondary"
                size: "sm"
                iconName: "layers"
                text: "分类"
                tip: "把图片和视频分到子文件夹"
                onClicked: pane.classifyRequested()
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
            cellSize: 168
            model: pane.mediaModel
            showSubtitles: pane.mediaModel.hasProgress === true // 看到 12:34 / 已看完 under videos played before
            onActivated: i => pane.openRequested(pane.dirModel.pathAt(i))
            EmptyState {
                anchors.centerIn: parent
                visible: grid.count === 0 && !pane.dirModel.loading
                iconName: "folder-open"
                title: "这里没有图片, 视频或文件夹"
                text: pane.dirModel.folder
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.BackButton
        onClicked: pane.upRequested()
    }

    component Key: AppAction { enabled: pane.active; group: "文件夹"; scopes: ["grid"] }
    Key { actionId: "grid.up"; title: "上一级"; iconName: "arrow-up"; defaultKeys: ["Backspace", "Alt+Up"]; onActivated: pane.upRequested() }
    Key { actionId: "grid.trash"; title: "选中的移到回收站"; iconName: "trash-2"; enabled: pane.active && grid.selectionCount > 0; defaultKeys: ["Del"]; onActivated: pane.trashSelected() }
    Key { actionId: "grid.classify"; title: "整理分类"; iconName: "folder-tree"; defaultKeys: ["Ctrl+L"]; onActivated: pane.classifyRequested() }
}
