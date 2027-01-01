// Image viewer: one image, filmstrip, info panel; prev / next in the folder's order without decoding every
// image a held key passes (ImageStage shows thumbnails until stepping pauses)
import QtQuick
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

FocusScope {
    id: pane
    required property var host
    required property DirModel dirModel
    required property var mediaModel
    property string path
    property bool active: visible
    property bool infoShown: false
    property string settledPath
    readonly property int row: dirModel.count >= 0 && path ? dirModel.indexOfPath(path) : -1
    readonly property int imageCount: {
        dirModel.count;
        let n = 0;
        for (let r = dirModel.stepFrom(-1, 1, true); r >= 0; r = dirModel.stepFrom(r, 1, true))
            ++n;
        return n;
    }
    readonly property int imageIndex: {
        let n = 0;
        for (let r = row; r >= 0; r = dirModel.stepFrom(r, -1, true))
            ++n;
        return row >= 0 ? n : 0;
    }
    property alias stage: stage
    signal shown(string path, string layer)
    signal gridRequested()
    signal videoRequested(string path)
    signal fullscreenRequested()

    function step(n) {
        if (row < 0)
            return;
        let to = dirModel.stepFrom(row, n, true);
        if (to < 0 && App.wrapAround)
            to = n > 0 ? dirModel.stepFrom(-1, 1, true) : dirModel.stepFrom(dirModel.count, -1, true);
        if (to < 0 || to === row) {
            bounce(n > 0 ? 1 : -1);
            return;
        }
        path = dirModel.pathAt(to);
    }
    function first() { const r = dirModel.stepFrom(-1, 1, true); if (r >= 0) path = dirModel.pathAt(r); }
    function last() { const r = dirModel.stepFrom(dirModel.count, -1, true); if (r >= 0) path = dirModel.pathAt(r); }
    function openPath(p) {
        const r = dirModel.indexOfPath(p);
        if (r < 0)
            return;
        if (dirModel.isVideoAt(r))
            videoRequested(p);
        else
            path = p;
    }
    function bounce(dir) {
        if (!Theme.reducedMotion) {
            bounceAnim.dir = dir;
            bounceAnim.restart();
        }
    }
    function trashCurrent() {
        const p = path, name = p.split("/").pop();
        let next = dirModel.stepFrom(row, 1, true);
        if (next < 0)
            next = dirModel.stepFrom(row, -1, true);
        const r = App.trash(p);
        if (!r.ok) {
            host.toast("无法移到回收站: " + r.error, "error");
            return;
        }
        path = next >= 0 ? dirModel.pathAt(next) : "";
        host.toast("已移到回收站: " + name, "info", 6000, "撤销", () => {
            if (App.restore(r.token))
                pane.path = p;
            else
                host.toast("无法恢复 " + name, "error");
        });
    }
    function copyCurrent() {
        if (path && App.copyImage(path))
            host.toast("已复制图片", "success");
    }

    onPathChanged: if (!path) settledPath = ""

    ImageStage {
        id: stage
        anchors.fill: parent
        anchors.rightMargin: info.visible ? info.width : 0
        path: pane.path
        view.wheelZooms: !App.wheelNavigates
        transform: Translate { id: shove }
        onShown: (p, layer) => pane.shown(p, layer)
        onDoubleClicked: pane.fullscreenRequested()
        onSettled: p => {
            pane.settledPath = p;
            MiteMiteImages.prefetchAround(pane.dirModel, pane.row);
            strip.follow(p);
        }
    }
    SequentialAnimation {
        id: bounceAnim
        property int dir: 1
        NumberAnimation { target: shove; property: "x"; to: -28 * bounceAnim.dir; duration: Theme.durFast; easing.type: Easing.OutQuad }
        NumberAnimation { target: shove; property: "x"; to: 0; duration: Theme.durBase; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeOut }
    }

    // wheel steps through the folder when set so; Ctrl+wheel still zooms
    Item {
        anchors.fill: stage
        WheelHandler {
            property real acc: 0
            target: null
            enabled: App.wheelNavigates
            acceptedModifiers: Qt.NoModifier
            onWheel: e => {
                acc += e.angleDelta.y || e.angleDelta.x;
                if (Math.abs(acc) >= 120) {
                    pane.step(acc < 0 ? 1 : -1);
                    acc = 0;
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.BackButton | Qt.ForwardButton
            onClicked: m => pane.step(m.button === Qt.ForwardButton ? 1 : -1)
        }
    }

    AutoHideOverlay {
        id: chrome
        hold: App.shooting || strip.activeFocus
        Filmstrip {
            id: strip
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.space3
            anchors.rightMargin: Theme.space3 + (info.visible ? info.width : 0)
            anchors.bottom: parent.bottom
            model: pane.mediaModel
            onPicked: p => pane.openPath(p)
        }
    }
    InfoPanel {
        id: info
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        visible: pane.infoShown
        path: pane.settledPath
        index: pane.imageIndex
        total: pane.imageCount
    }

    component Key: AppAction { enabled: pane.active; group: "看图"; scopes: ["viewer"] }
    Key { actionId: "viewer.next"; title: "下一张"; iconName: "chevron-right"; defaultKeys: ["Right", "PgDown", "Space"]; onActivated: pane.step(1) }
    Key { actionId: "viewer.prev"; title: "上一张"; iconName: "chevron-left"; defaultKeys: ["Left", "PgUp", "Backspace"]; onActivated: pane.step(-1) }
    Key { actionId: "viewer.first"; title: "第一张"; defaultKeys: ["Home"]; onActivated: pane.first() }
    Key { actionId: "viewer.last"; title: "最后一张"; defaultKeys: ["End"]; onActivated: pane.last() }
    Key { actionId: "viewer.trash"; title: "移到回收站"; iconName: "trash-2"; defaultKeys: ["Del"]; onActivated: pane.trashCurrent() }
    Key { actionId: "viewer.grid"; title: "网格"; iconName: "layout-dashboard"; defaultKeys: ["Return", "Enter"]; onActivated: pane.gridRequested() }
    // fullscreen: leaves fullscreen first, then a second press goes back to the folder
    Key {
        actionId: "viewer.back"; title: "返回文件夹"; iconName: "arrow-left"; defaultKeys: ["Esc"]
        onActivated: pane.host.fullscreen ? pane.host.showNormal() : pane.gridRequested()
    }
    Key { actionId: "viewer.copy"; title: "复制图片"; iconName: "copy"; defaultKeys: ["Ctrl+C"]; onActivated: pane.copyCurrent() }
    Key { actionId: "viewer.rotateRight"; title: "顺时针旋转"; iconName: "redo-2"; defaultKeys: ["R"]; onActivated: stage.turn = (stage.turn + 90) % 360 }
    Key { actionId: "viewer.rotateLeft"; title: "逆时针旋转"; iconName: "rotate-ccw"; defaultKeys: ["Shift+R"]; onActivated: stage.turn = (stage.turn + 270) % 360 }
    Key { actionId: "viewer.info"; title: "图片信息"; iconName: "info"; checkable: true; checked: pane.infoShown; defaultKeys: ["I"]; onActivated: pane.infoShown = !pane.infoShown }
    Key { actionId: "viewer.zoomIn"; title: "放大"; iconName: "zoom-in"; defaultKeys: ["+", "="]; onActivated: stage.view.zoomIn() }
    Key { actionId: "viewer.zoomOut"; title: "缩小"; iconName: "zoom-out"; defaultKeys: ["-"]; onActivated: stage.view.zoomOut() }
    Key { actionId: "viewer.fit"; title: "适应窗口"; iconName: "maximize"; defaultKeys: ["0"]; onActivated: stage.view.fit() }
    Key { actionId: "viewer.actualSize"; title: "原始大小"; defaultKeys: ["1"]; onActivated: stage.view.actualSize() }
}
