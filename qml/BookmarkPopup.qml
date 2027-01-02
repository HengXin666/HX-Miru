// 书签 list over the player bar: one row per bookmark, in time order. A click on a row seeks there; the pencil edits
// its note in place (Enter or clicking away saves, empty clears), the bin removes it. edit(time) opens the list with
// that row's note being edited (Ctrl+B: a bookmark with a note).
import QtQuick
import QtQuick.Controls.Basic as B
import HxUi

MediaPopup {
    id: popup
    required property var bookmarks // a Bookmarks
    property var clock: s => String(s)
    property real editing: -1 // the time of the row whose note is open
    signal seekRequested(real time)

    function edit(time) {
        editing = time;
        open();
    }
    onOpenedChanged: if (!opened) editing = -1

    Column {
        width: 300
        spacing: 0
        Text {
            width: parent.width
            height: 26
            leftPadding: Theme.space3
            verticalAlignment: Text.AlignVCenter
            text: "书签  B 添加  ·  Ctrl+B 带备注"
            color: Theme.mediaInkMuted
            font.pixelSize: Theme.fontCaption
        }
        Text {
            visible: popup.bookmarks.list.length === 0
            width: parent.width
            height: 40
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: "还没有书签"
            color: Theme.mediaInkMuted
            font.pixelSize: Theme.fontBody
        }
        ListView {
            id: rows
            width: parent.width
            height: Math.min(contentHeight, 32 * 8)
            clip: true
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            model: popup.bookmarks.list
            HxSmoothScroll.duration: Theme.durBase // HX-UI-Qt smooth wheel, 1:1 touchpad
            delegate: B.AbstractButton {
                id: row
                required property var modelData
                readonly property bool editingThis: Math.abs(popup.editing - modelData.time) < 0.001
                width: rows.width
                height: 32
                hoverEnabled: true
                onClicked: popup.seekRequested(modelData.time)
                background: Rectangle {
                    radius: Theme.radiusSm - 2
                    color: row.pressed ? Theme.mediaHover : row.hovered ? Qt.rgba(Theme.mediaHover.r, Theme.mediaHover.g, Theme.mediaHover.b, Theme.mediaHover.a * 0.7) : "transparent"
                }
                contentItem: Item {
                    Text {
                        id: time
                        anchors.left: parent.left
                        anchors.leftMargin: Theme.space3
                        anchors.verticalCenter: parent.verticalCenter
                        width: 64
                        text: popup.clock(row.modelData.time)
                        color: Theme.mediaInk
                        font.pixelSize: Theme.fontBody
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        visible: !row.editingThis
                        anchors.left: time.right
                        anchors.right: tools.left
                        anchors.rightMargin: Theme.space1
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.note || "无备注"
                        elide: Text.ElideRight
                        color: row.modelData.note ? Theme.mediaInk : Theme.mediaInkMuted
                        font.pixelSize: Theme.fontBody
                    }
                    TextField {
                        id: noteField
                        visible: row.editingThis
                        anchors.left: time.right
                        anchors.right: tools.left
                        anchors.rightMargin: Theme.space1
                        anchors.verticalCenter: parent.verticalCenter
                        size: "sm"
                        placeholderText: "备注, 回车保存"
                        onVisibleChanged: if (visible) { text = row.modelData.note; forceActiveFocus(); }
                        onAccepted: focus = false
                        onEditingFinished: {
                            if (!row.editingThis)
                                return;
                            popup.bookmarks.setNote(row.modelData.time, text);
                            popup.editing = -1;
                        }
                    }
                    Row {
                        id: tools
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.space1
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        visible: row.hovered || row.editingThis
                        GlyphButton { iconName: "pencil"; size: 14; tip: "备注"; onClicked: popup.editing = row.modelData.time }
                        GlyphButton { iconName: "trash-2"; size: 14; tip: "删除"; onClicked: popup.bookmarks.remove(row.modelData.time) }
                    }
                }
            }
        }
    }
}
