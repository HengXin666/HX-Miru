// The actions of 看图, 文件夹 and 最近播放: here, not inside the pages, so they are registered from the start (设置 →
// 快捷键 and the command palette list them before a page is made; the PageHost makes pages on first use) and run
// only on the page that shows. As PlayerActions for the player
import QtQuick
import HxMiteMite.App

Item {
    id: root
    required property var pages
    required property var host
    readonly property var viewer: pages.viewer
    readonly property var grid: pages.grid
    readonly property var recent: pages.recent
    readonly property bool viewerOn: viewer !== null && viewer.active
    readonly property bool gridOn: grid !== null && grid.active
    readonly property bool recentOn: recent !== null && recent.active

    component ViewerKey: AppAction { enabled: root.viewerOn; group: "看图"; scopes: ["viewer"] }
    ViewerKey { actionId: "viewer.next"; title: "下一张"; iconName: "chevron-right"; defaultKeys: ["Right", "PgDown", "Space"]; onActivated: root.viewer.step(1) }
    ViewerKey { actionId: "viewer.prev"; title: "上一张"; iconName: "chevron-left"; defaultKeys: ["Left", "PgUp", "Backspace"]; onActivated: root.viewer.step(-1) }
    ViewerKey { actionId: "viewer.first"; title: "第一张"; defaultKeys: ["Home"]; onActivated: root.viewer.first() }
    ViewerKey { actionId: "viewer.last"; title: "最后一张"; defaultKeys: ["End"]; onActivated: root.viewer.last() }
    ViewerKey { actionId: "viewer.trash"; title: "移到回收站"; iconName: "trash-2"; defaultKeys: ["Del"]; onActivated: root.viewer.trashCurrent() }
    ViewerKey { actionId: "viewer.grid"; title: "网格"; iconName: "layout-dashboard"; defaultKeys: ["Return", "Enter"]; onActivated: root.viewer.gridRequested() }
    // fullscreen: leaves fullscreen first, then a second press goes back to the folder
    ViewerKey {
        actionId: "viewer.back"; title: "返回文件夹"; iconName: "arrow-left"; defaultKeys: ["Esc"]
        onActivated: root.host.fullscreen ? root.host.showNormal() : root.viewer.gridRequested()
    }
    ViewerKey { actionId: "viewer.copy"; title: "复制图片"; iconName: "copy"; defaultKeys: ["Ctrl+C"]; onActivated: root.viewer.copyCurrent() }
    ViewerKey { actionId: "viewer.rotateRight"; title: "顺时针旋转"; iconName: "redo-2"; defaultKeys: ["R"]; onActivated: root.viewer.stage.turn = (root.viewer.stage.turn + 90) % 360 }
    ViewerKey { actionId: "viewer.rotateLeft"; title: "逆时针旋转"; iconName: "rotate-ccw"; defaultKeys: ["Shift+R"]; onActivated: root.viewer.stage.turn = (root.viewer.stage.turn + 270) % 360 }
    ViewerKey {
        actionId: "viewer.info"; title: "图片信息"; iconName: "info"; checkable: true; checked: root.viewer !== null && root.viewer.infoShown
        defaultKeys: ["I"]; onActivated: root.viewer.infoShown = !root.viewer.infoShown
    }
    ViewerKey { actionId: "viewer.zoomIn"; title: "放大"; iconName: "zoom-in"; defaultKeys: ["+", "="]; onActivated: root.viewer.stage.view.zoomIn() }
    ViewerKey { actionId: "viewer.zoomOut"; title: "缩小"; iconName: "zoom-out"; defaultKeys: ["-"]; onActivated: root.viewer.stage.view.zoomOut() }
    ViewerKey { actionId: "viewer.fit"; title: "适应窗口"; iconName: "maximize"; defaultKeys: ["0"]; onActivated: root.viewer.stage.view.fit() }
    ViewerKey { actionId: "viewer.actualSize"; title: "原始大小"; defaultKeys: ["1"]; onActivated: root.viewer.stage.view.actualSize() }

    component GridKey: AppAction { enabled: root.gridOn; group: "文件夹"; scopes: ["grid"] }
    GridKey { actionId: "grid.up"; title: "上一级"; iconName: "arrow-up"; defaultKeys: ["Backspace", "Alt+Up"]; onActivated: root.grid.upRequested() }
    GridKey {
        actionId: "grid.trash"; title: "选中的移到回收站"; iconName: "trash-2"; defaultKeys: ["Del"]
        enabled: root.gridOn && root.grid.grid.selectionCount > 0; onActivated: root.grid.trashSelected()
    }
    GridKey { actionId: "grid.classify"; title: "整理分类"; iconName: "folder-tree"; defaultKeys: ["Ctrl+L"]; onActivated: root.grid.classifyRequested() }

    AppAction {
        actionId: "recent.remove"; title: "从最近播放移除"; iconName: "x"; group: "最近播放"; scopes: ["recent"]; defaultKeys: ["Del"]
        enabled: root.recentOn && root.recent.shelf.count > 0
        onActivated: root.recent.grid.selectionCount ? root.recent.removeSelected()
                   : root.recent.removeRows(root.recent.grid.currentIndex >= 0 ? [root.recent.grid.currentIndex] : [])
    }
    // one Esc for the page: ends 选择 first, then leaves fullscreen
    AppAction {
        actionId: "recent.escape"; title: "退出选择 / 退出全屏"; group: "最近播放"; scopes: ["recent"]; defaultKeys: ["Esc"]
        enabled: root.recentOn && ((root.recent.selecting && !root.recent.confirmClear.opened) || root.host.fullscreen)
        onActivated: root.recent.selecting && !root.recent.confirmClear.opened ? root.recent.selecting = false : root.host.showNormal()
    }
}
