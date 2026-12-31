// 番剧: the shows under the anime root with cover, episode count and where to continue
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

FocusScope {
    id: pane
    required property var host
    property bool active: visible
    property alias shelf: shelf
    signal playRequested(string path)
    signal folderRequested(string path)

    function refresh() { shelf.refresh(); }

    AnimeShelf { id: shelf; root: App.animeRoot }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.space3
            Layout.leftMargin: Theme.space4
            spacing: Theme.space2
            Text {
                text: "番剧"
                color: Theme.foreground
                font.pixelSize: Theme.fontLarge
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space2
                text: App.animeRoot ? App.animeRoot + "  ·  " + shelf.count + " 部" : ""
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideMiddle
            }
            Button {
                kind: "ghost"
                size: "sm"
                iconName: "folder-open"
                text: "打开文件夹"
                visible: grid.currentIndex >= 0
                onClicked: pane.folderRequested(shelf.get(grid.currentIndex).path)
            }
            Button {
                kind: "secondary"
                size: "sm"
                iconName: "folder"
                text: "选择目录"
                onClicked: folderDialog.open()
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
            onActivated: i => pane.playRequested(shelf.get(i).continuePath)
        }
        Item { // a nested layout does not stretch: centre the placeholder in a filler
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: shelf.count === 0
            EmptyState {
                anchors.centerIn: parent
                iconName: "library"
                title: App.animeRoot ? "这个目录下还没有番剧" : "还没有番剧目录"
                text: App.animeRoot ? App.animeRoot + " 的每个子文件夹算一部" : "默认读取 ~/Videos/Anime, 每个子文件夹算一部"
                actionText: "选择目录"
                actionIcon: "folder-open"
                onAction: folderDialog.open()
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "选择番剧目录"
        currentFolder: App.animeRoot ? App.toUrl(App.animeRoot) : ""
        onAccepted: App.animeRoot = App.toLocalPath(selectedFolder)
    }
}
