// 命令面板 (Ctrl+Shift+P, Ctrl+K): search the actions that can run on this page and run one; each row shows its
// keys. Typed keys stay in the field, so a player key such as Space or Up never fires while searching
import QtQuick
import QtQuick.Controls.Basic as B
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

B.Popup {
    id: palette
    property var all: []
    property string query: ""
    property int current: 0
    readonly property var matches: rank(all, query)
    property alias field: field

    // every word must hit the title, the group, the id or a key; title hits first, then in the registry's order
    function rank(list, q) {
        const words = q.toLowerCase().split(/\s+/).filter(w => w);
        if (!words.length)
            return list;
        const scored = [];
        list.forEach((a, i) => {
            const title = a.title.toLowerCase();
            const rest = (a.group + " " + a.id + " " + a.keys.join(" ")).toLowerCase();
            let score = 0;
            for (const w of words) {
                const s = title.startsWith(w) ? 0 : title.includes(w) ? 1 : rest.includes(w) ? 2 : subsequence(title, w) ? 3 : -1;
                if (s < 0)
                    return;
                score += s;
            }
            scored.push({ a: a, score: score, i: i });
        });
        return scored.sort((x, y) => x.score - y.score || x.i - y.i).map(x => x.a);
    }
    function subsequence(text, w) {
        let j = 0;
        for (let i = 0; i < text.length && j < w.length; ++i)
            if (text[i] === w[j])
                ++j;
        return j === w.length;
    }
    function show() {
        all = Actions.entries.filter(a => a.enabled && a.id !== "window.palette");
        field.text = "";
        current = 0;
        open();
        field.forceActiveFocus();
    }
    // closes first, so the action sees the page without the palette over it
    function run(i) {
        const a = matches[i];
        if (!a)
            return;
        close();
        Qt.callLater(() => Actions.trigger(a.id));
    }
    function move(d) {
        if (matches.length)
            current = (current + d + matches.length) % matches.length;
    }

    parent: B.Overlay.overlay
    modal: true
    focus: true
    closePolicy: B.Popup.CloseOnEscape | B.Popup.CloseOnPressOutside
    width: Math.min(580, parent ? parent.width - 48 : 580)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(parent.height * 0.12) : 0
    padding: Theme.space2
    B.Overlay.modal: Rectangle { color: Theme.scrim }
    background: PopupSurface { radius: Theme.radiusXl; elevation: 2 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.reducedMotion ? 0 : Theme.durFast } }

    contentItem: ColumnLayout {
        spacing: Theme.space2
        SearchField {
            id: field
            Layout.fillWidth: true
            size: "lg"
            placeholderText: "搜索动作: 截图, 字幕, 全屏, 倍速…"
            onTextChanged: { palette.query = text; palette.current = 0; }
            Keys.onShortcutOverride: e => e.accepted = true
            Keys.onPressed: e => {
                if (e.key === Qt.Key_Down) palette.move(1);
                else if (e.key === Qt.Key_Up) palette.move(-1);
                else if (e.key === Qt.Key_PageDown) palette.move(8);
                else if (e.key === Qt.Key_PageUp) palette.move(-8);
                else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) palette.run(palette.current);
                else if (e.key === Qt.Key_Escape) { if (field.text) field.clear(); else palette.close(); }
                else return;
                e.accepted = true;
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 40 * 9)
            visible: count > 0
            clip: true
            model: palette.matches
            currentIndex: palette.current
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            B.ScrollBar.vertical: ScrollBar {}
            delegate: B.AbstractButton {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 40
                hoverEnabled: true
                onHoveredChanged: if (hovered) palette.current = index
                onClicked: palette.run(index)
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: row.index === palette.current ? Theme.popoverHover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: Theme.space3
                    Item {
                        Layout.leftMargin: Theme.space2
                        implicitWidth: 16
                        implicitHeight: 16
                        Icon {
                            anchors.centerIn: parent
                            name: row.modelData.checkable ? (row.modelData.checked ? "check" : "") : row.modelData.iconName
                            size: 16
                            color: Theme.mutedForeground
                        }
                    }
                    Text {
                        text: row.modelData.title
                        color: Theme.popoverForeground
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        text: row.modelData.group
                        color: Theme.textFaint
                        font.pixelSize: Theme.fontSmall
                    }
                    KeyChips { keys: row.modelData.keys; Layout.rightMargin: Theme.space2 }
                }
            }
        }
        Text {
            visible: list.count === 0
            Layout.fillWidth: true
            Layout.topMargin: Theme.space4
            Layout.bottomMargin: Theme.space4
            horizontalAlignment: Text.AlignHCenter
            text: "没有匹配「" + palette.query + "」的动作"
            color: Theme.mutedForeground
            font.pixelSize: Theme.fontBody
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space2
            Layout.bottomMargin: Theme.space1
            text: "↑ ↓ 选择    Enter 执行    Esc 关闭    快捷键可在 设置 → 快捷键 里改"
            color: Theme.textFaint
            font.pixelSize: Theme.fontCaption
        }
    }
}
