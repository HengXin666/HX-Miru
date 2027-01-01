// 打开文件 / 打开文件夹 (Ctrl+O, Ctrl+Shift+O, the welcome page): the system's dialogs, the pick goes to opened(path)
import QtQuick
import QtQuick.Dialogs
import HxMiteMite.App

Item {
    id: dialogs
    property string folder // where the dialogs start; empty: the home folder
    readonly property bool busy: fileDialog.visible || folderDialog.visible
    signal opened(string path)
    function openFile() { fileDialog.open(); }
    function openFolder() { folderDialog.open(); }

    FileDialog {
        id: fileDialog
        title: "打开文件"
        currentFolder: dialogs.folder ? App.toUrl(dialogs.folder) : ""
        nameFilters: ["视频和图片 (*.mkv *.mp4 *.webm *.avi *.mov *.m4v *.flv *.wmv *.ts *.m2ts *.rmvb *.jpg *.jpeg *.png *.webp *.gif *.avif *.heic *.jxl *.bmp)", "全部文件 (*)"]
        onAccepted: dialogs.opened(App.toLocalPath(selectedFile))
    }
    FolderDialog {
        id: folderDialog
        title: "打开文件夹"
        currentFolder: dialogs.folder ? App.toUrl(dialogs.folder) : ""
        onAccepted: dialogs.opened(App.toLocalPath(selectedFolder))
    }
}
