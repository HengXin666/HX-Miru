// Side panel with the current image's file facts and EXIF basics (I toggles it)
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

Rectangle {
    id: panel
    property string path
    property int index: 0
    property int total: 0
    readonly property var file: path ? App.fileInfo(path) : ({})
    readonly property var meta: path && visible ? MiteMiteImages.metadata(path) : ({})
    readonly property var rows: {
        const m = meta, out = [];
        const add = (k, v) => { if (v !== undefined && v !== null && String(v).length) out.push({ key: k, value: String(v) }); };
        add("位置", total > 0 ? index + " / " + total : "");
        add("大小", file.sizeText);
        add("尺寸", m.width ? m.width + " × " + m.height : "");
        add("格式", m.format);
        add("修改时间", file.modified);
        add("相机", m.camera);
        add("镜头", m.lens);
        add("曝光", m.exposure);
        add("光圈", m.aperture);
        add("ISO", m.iso);
        add("焦距", m.focal);
        add("拍摄时间", m.taken);
        add("软件", m.software);
        return out;
    }

    width: 300
    color: Theme.card
    border.color: Theme.border

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.space4
        spacing: Theme.space2
        Text {
            Layout.fillWidth: true
            text: panel.file.name || ""
            color: Theme.foreground
            font.pixelSize: Theme.fontLarge
            font.weight: Font.DemiBold
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            text: panel.file.dir || ""
            color: Theme.mutedForeground
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideMiddle
        }
        Rectangle { Layout.fillWidth: true; Layout.topMargin: Theme.space2; height: 1; color: Theme.border }
        Repeater {
            model: panel.rows
            delegate: KeyValueRow {
                required property var modelData
                Layout.fillWidth: true
                key: modelData.key
                value: modelData.value
                keyMaxWidth: 72
            }
        }
        Item { Layout.fillHeight: true }
        Text {
            Layout.fillWidth: true
            text: "I 关闭  ·  R 旋转  ·  Del 删除  ·  Ctrl+C 复制"
            color: Theme.textFaint
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.WordWrap
        }
    }
}
