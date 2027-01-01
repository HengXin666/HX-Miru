// Over the player when a file does not play: what went wrong in plain words (PlaybackError), mpv's own text behind
// 详情, and the two ways on: 返回 (Esc does the same) and 下一个 (the next video of the folder, when there is one)
import QtQuick
import QtQuick.Layouts
import HxUi

Item {
    id: panel
    property var error: ({})     // {title, hint, detail}; empty: hidden
    property string fileName
    property string nextName     // empty: no 下一个
    property bool detailShown: false
    signal backRequested()
    signal nextRequested()

    visible: !!(error && error.title)
    onVisibleChanged: detailShown = false

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: w => w.accepted = true } // the picture below stays still

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Theme.space5, 520)
        height: column.implicitHeight + 2 * Theme.space5
        radius: Theme.radiusLg
        color: Theme.mediaSurface
        border.color: Theme.mediaTrack

        ColumnLayout {
            id: column
            anchors.fill: parent
            anchors.margins: Theme.space5
            spacing: Theme.space3

            RowLayout {
                spacing: Theme.space2
                Icon { name: "circle-alert"; size: 22; color: Theme.warning }
                Text {
                    Layout.fillWidth: true
                    text: panel.error ? panel.error.title || "" : ""
                    color: Theme.mediaInk
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
            }
            Text {
                Layout.fillWidth: true
                text: panel.fileName
                color: Theme.mediaInkMuted
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideMiddle
            }
            Text {
                Layout.fillWidth: true
                text: panel.error ? panel.error.hint || "" : ""
                color: Theme.mediaInk
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }
            MediaTextButton {
                text: panel.detailShown ? "收起详情" : "详情"
                fontSize: Theme.fontSmall
                height: 26
                onClicked: panel.detailShown = !panel.detailShown
            }
            TextEdit {
                Layout.fillWidth: true
                visible: panel.detailShown
                readOnly: true
                selectByMouse: true
                text: panel.error ? panel.error.detail || "" : ""
                color: Theme.mediaInkMuted
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSmall
                wrapMode: TextEdit.Wrap
            }
            RowLayout {
                Layout.topMargin: Theme.space2
                spacing: Theme.space2
                Item { Layout.fillWidth: true }
                Button { objectName: "errorBack"; kind: "secondary"; iconName: "arrow-left"; text: "返回"; onClicked: panel.backRequested() }
                Button {
                    objectName: "errorNext"
                    visible: panel.nextName !== ""
                    kind: "primary"
                    iconName: "skip-forward"
                    text: "下一个"
                    tip: panel.nextName
                    onClicked: panel.nextRequested()
                }
            }
        }
    }
}
