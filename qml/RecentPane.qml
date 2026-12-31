// 最近播放: videos from the watch progress, newest first
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

FocusScope {
    id: pane
    required property var host
    property alias shelf: shelf
    signal playRequested(string path)
    signal folderRequested(string path)

    function refresh() { shelf.refresh(); }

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
                text: "最近播放"
                color: Theme.foreground
                font.pixelSize: Theme.fontLarge
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space2
                text: shelf.count ? shelf.count + " 个" : ""
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSmall
            }
            Button {
                kind: "ghost"
                size: "sm"
                iconName: "folder-open"
                text: "打开所在文件夹"
                visible: grid.currentIndex >= 0
                onClicked: pane.folderRequested(shelf.get(grid.currentIndex).folder)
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
            multiSelect: false
            showSubtitles: true
            model: shelf
            onActivated: i => pane.playRequested(shelf.get(i).path)
        }
        Item { // a nested layout does not stretch: centre the placeholder in a filler
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: shelf.count === 0
            EmptyState {
                anchors.centerIn: parent
                iconName: "clock"
                title: "还没有播放记录"
                text: "看过的视频会按时间排在这里, 接着上次的位置播"
                actionText: "打开文件夹"
                actionIcon: "folder-open"
                onAction: pane.folderRequested(App.homeDir())
            }
        }
    }
}
