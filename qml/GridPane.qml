// The folder as a thumbnail grid: filter chips, multi-select, open, move to trash, 分类
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiru.Core
import HxMiru.App

FocusScope {
    id: pane
    required property var host
    required property DirModel dirModel
    required property var mediaModel
    property bool active: visible
    property alias grid: grid
    signal openRequested(string path)
    signal classifyRequested()

    function focusPath(p) {
        const r = dirModel.indexOfPath(p);
        if (r >= 0) {
            grid.select(r, 0);
            grid.positionViewAtIndex(r, GridView.Contain);
        }
        grid.forceActiveFocus();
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
            onActivated: i => pane.openRequested(pane.dirModel.pathAt(i))
            EmptyState {
                anchors.centerIn: parent
                visible: grid.count === 0 && !pane.dirModel.loading
                iconName: "folder-open"
                title: "这里没有图片或视频"
                text: pane.dirModel.folder
            }
        }
    }

    Shortcut { enabled: pane.active; sequences: [StandardKey.Delete]; onActivated: if (grid.selectionCount) pane.trashSelected() }
    Shortcut { enabled: pane.active; sequence: "Ctrl+L"; onActivated: pane.classifyRequested() }
}
