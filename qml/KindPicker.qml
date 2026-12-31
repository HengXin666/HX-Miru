// Which kind of video a settings group edits: 番剧 (anime folders) or 其他视频; each keeps its own choices
import QtQuick
import QtQuick.Layouts
import HxUi

RowLayout {
    id: root
    property string kind: "anime"
    signal picked(string kind)
    Layout.fillWidth: true
    spacing: Theme.space3
    Text {
        Layout.fillWidth: true
        text: "番剧文件夹和其他视频各记一套"
        color: Theme.mutedForeground
        font.pixelSize: Theme.fontSmall
        elide: Text.ElideRight
    }
    SegmentedControl {
        size: "sm"
        model: ["番剧", "其他视频"]
        currentIndex: root.kind === "video" ? 1 : 0
        onActivated: i => root.picked(i === 1 ? "video" : "anime")
    }
}
