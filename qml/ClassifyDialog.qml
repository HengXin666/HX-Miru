// 分类: preview of the Classifier plan (counts + list), apply, undo the last run
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.Core

Dialog {
    id: dlg
    required property var host
    property string folder
    property var plan: []
    readonly property int images: plan.filter(p => p.kind === "image").length
    readonly property int videos: plan.length - images

    function show(dir) {
        folder = dir;
        plan = classifier.planFor(dir);
        undoButton.enabled = classifier.canUndo(dir);
        open();
    }
    function undo() {
        const n = classifier.undoLast(folder);
        host.toast(n > 0 ? "已撤销分类, 移回 " + n + " 个文件" : "没有可撤销的分类", n > 0 ? "success" : "info");
    }

    title: "分类整理"
    iconName: "layers"
    dialogWidth: 520
    text: plan.length === 0 ? "这个文件夹顶层没有需要整理的图片或视频"
        : "图片 " + images + " 个 → " + classifier.imageFolder + "/,  视频 " + videos + " 个 → " + classifier.videoFolder + "/"

    Classifier {
        id: classifier
        onFailed: msg => dlg.host.toast("分类失败: " + msg, "error")
    }

    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 260)
        visible: dlg.plan.length > 0
        clip: true
        model: dlg.plan
        HxSmoothScroll.duration: Theme.durBase // HX-UI-Qt smooth wheel, 1:1 touchpad
        boundsBehavior: Flickable.StopAtBounds
        delegate: RowLayout {
            required property var modelData
            width: ListView.view.width
            height: 30
            spacing: Theme.space2
            Icon { name: modelData.kind === "video" ? "play" : "image"; size: 14; color: Theme.mutedForeground }
            Text {
                Layout.fillWidth: true
                text: modelData.name
                color: Theme.foreground
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideMiddle
            }
            Tag { text: modelData.to.split("/").slice(-2, -1)[0] || ""; selected: modelData.kind === "video" }
        }
    }

    buttons: [
        Button {
            id: undoButton
            kind: "ghost"
            iconName: "rotate-ccw"
            text: "撤销上次"
            onClicked: { dlg.close(); dlg.undo(); }
        },
        Button { text: "取消"; onClicked: dlg.close() },
        Button {
            kind: "primary"
            text: "整理 " + dlg.plan.length + " 个文件"
            enabled: dlg.plan.length > 0
            onClicked: {
                dlg.close();
                const n = classifier.applyPlan(dlg.folder);
                if (n > 0)
                    dlg.host.toast("已整理 " + n + " 个文件", "success", 8000, "撤销", () => dlg.undo());
            }
        }
    ]
}
