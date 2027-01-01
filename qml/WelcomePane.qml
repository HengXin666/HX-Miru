// The first launch, before any folder was opened: what the app does and the ways in (open a file or a folder, drag
// one onto the window, or browse the pictures folder)
import QtQuick
import QtQuick.Layouts
import HxUi

FocusScope {
    id: pane
    signal openFileRequested()
    signal openFolderRequested()
    signal browseRequested()

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Theme.space5, 460)
        spacing: Theme.space3
        Icon { Layout.alignment: Qt.AlignHCenter; name: "film"; size: 44; color: Theme.brand }
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: "欢迎使用 HX-MiteMite"
            color: Theme.foreground
            font.pixelSize: Theme.fontDisplay
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: "看番, 看视频, 看图。打开一个文件或文件夹开始, 也可以直接把它们拖进窗口"
            color: Theme.mutedForeground
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Theme.space3
            spacing: Theme.space2
            Button { kind: "primary"; size: "lg"; iconName: "file"; text: "打开文件"; tip: "Ctrl+O"; onClicked: pane.openFileRequested() }
            Button { kind: "secondary"; size: "lg"; iconName: "folder-open"; text: "打开文件夹"; tip: "Ctrl+Shift+O"; onClicked: pane.openFolderRequested() }
        }
        Button {
            Layout.alignment: Qt.AlignHCenter
            kind: "ghost"
            size: "sm"
            text: "先看看图片文件夹"
            onClicked: pane.browseRequested()
        }
    }
}
