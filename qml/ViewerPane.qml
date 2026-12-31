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

    component Key: Shortcut { enabled: pane.active; context: Qt.WindowShortcut }
    Key { sequences: ["Right", "PgDown", "Space"]; onActivated: pane.step(1) }
    Key { sequences: ["Left", "PgUp", "Backspace"]; onActivated: pane.step(-1) }
    Key { sequence: "Home"; onActivated: pane.first() }
    Key { sequence: "End"; onActivated: pane.last() }
    Key { sequences: [StandardKey.Delete]; onActivated: pane.trashCurrent() }
    Key { sequences: ["Return", "Enter"]; onActivated: pane.gridRequested() }
    Key { sequence: "Esc"; enabled: pane.active && !pane.host.fullscreen; onActivated: pane.gridRequested() }
    Key { sequences: [StandardKey.Copy]; onActivated: pane.copyCurrent() }
    Key { sequence: "R"; onActivated: stage.turn = (stage.turn + 90) % 360 }
    Key { sequence: "Shift+R"; onActivated: stage.turn = (stage.turn + 270) % 360 }
    Key { sequence: "I"; onActivated: pane.infoShown = !pane.infoShown }
    Key { sequences: ["+", "="]; onActivated: stage.view.zoomIn() }
    Key { sequence: "-"; onActivated: stage.view.zoomOut() }
    Key { sequence: "0"; onActivated: stage.view.fit() }
    Key { sequence: "1"; onActivated: stage.view.actualSize() }
}
