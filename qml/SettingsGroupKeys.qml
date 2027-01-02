// 设置 → 快捷键: every registered action with its keys; + records a new key, × on a key removes it, a key another
// action on the same page already has is flagged with that action's name and can be taken over; 恢复默认 per row
// or for all. Saved by Actions in keys.ini and applied at once
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

SettingsSection {
    id: group
    title: "快捷键"
    description: "菜单, 命令面板和按键用的是同一份动作表; 改完立即生效"
    iconName: "keyboard"
    order: 60

    property string query: ""
    property string recording: "" // the action waiting for its new key
    property var pending: null // {id, key, others}: a recorded key another action already has

    readonly property var rows: Actions.entries
    readonly property var shown: {
        const q = query.trim().toLowerCase();
        if (!q)
            return rows;
        return rows.filter(r => (r.title + " " + r.group + " " + r.keys.join(" ")).toLowerCase().includes(q));
    }
    readonly property var groupNames: {
        const out = [];
        shown.forEach(r => { if (!out.includes(r.group)) out.push(r.group); });
        return out;
    }
    readonly property int customizedCount: rows.filter(r => r.customized).length

    function titleOf(id) {
        const r = rows.find(x => x.id === id);
        return r ? r.title : id;
    }
    function addKey(id, key) {
        Actions.setKeys(id, Actions.keys(id).concat([key]));
    }
    function record(id, key) {
        recording = "";
        if (Actions.keys(id).includes(key))
            return;
        const others = Actions.conflicts(id, key);
        if (others.length)
            pending = { id: id, key: key, others: others };
        else
            addKey(id, key);
    }
    // the other actions give the key up; this one takes it
    function takeOver() {
        const p = pending;
        pending = null;
        p.others.forEach(o => Actions.setKeys(o, Actions.keys(o).filter(k => k !== p.key)));
        addKey(p.id, p.key);
    }
    function removeKey(id, key) {
        Actions.setKeys(id, Actions.keys(id).filter(k => k !== key));
    }
    onVisibleChanged: if (!visible) { recording = ""; pending = null; }

    SettingsGroup {
        SettingRow {
            title: "搜索动作"
            text: group.customizedCount ? "已改过 " + group.customizedCount + " 个动作的快捷键" : "全部是默认快捷键"
            SearchField { implicitWidth: 240; placeholderText: "名字或按键"; onTextChanged: group.query = text }
            Button {
                size: "sm"
                iconName: "rotate-ccw"
                text: "全部恢复默认"
                enabled: group.customizedCount > 0
                onClicked: confirmReset.open()
            }
        }
    }

    Repeater {
        model: group.groupNames
        SettingsGroup {
            id: card
            required property string modelData
            title: modelData
            Repeater {
                model: group.shown.filter(r => r.group === card.modelData)
                KeyRow {}
            }
        }
    }

    Text {
        visible: group.shown.length === 0
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        text: "没有匹配「" + group.query + "」的动作"
        color: Theme.mutedForeground
        font.pixelSize: Theme.fontBody
    }

    ConfirmDialog {
        id: confirmReset
        title: "全部恢复默认?"
        text: "改过的 " + group.customizedCount + " 个动作回到默认快捷键。"
        confirmText: "恢复默认"
        onAccepted: Actions.resetAll()
    }

    component KeyRow: ColumnLayout {
        id: row
        required property var modelData
        required property int index
        readonly property bool isRecording: group.recording === modelData.id
        readonly property bool isPending: group.pending !== null && group.pending.id === modelData.id
        // what the settings page's search matches (SettingsGroup filters rows by title / keywords)
        readonly property string title: modelData.title
        readonly property string keywords: modelData.group + " " + modelData.id + " " + modelData.keys.join(" ")
        Layout.fillWidth: true
        spacing: Theme.space2

        // the inset list's hairline (SettingsGroup draws it only for SettingRows)
        Rectangle { visible: row.index > 0; Layout.fillWidth: true; implicitHeight: Theme.hairline; color: Theme.divider }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: row.index > 0 ? 0 : Theme.space2
            Layout.bottomMargin: Theme.space2
            spacing: Theme.space3
            Icon { name: row.modelData.iconName; size: 16; color: Theme.mutedForeground; Layout.preferredWidth: 16 }
            Text {
                Layout.fillWidth: true
                text: row.modelData.title
                color: Theme.foreground
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
            }
            Badge { visible: row.modelData.customized; text: "已改"; tone: "brand" }
            Text {
                visible: !row.modelData.keys.length && !row.isRecording
                text: "未绑定"
                color: Theme.textFaint
                font.pixelSize: Theme.fontSmall
            }
            Repeater {
                model: row.modelData.keys
                Tag {
                    required property string modelData
                    text: Actions.keyText(modelData)
                    removable: true
                    onRemoved: group.removeKey(row.modelData.id, modelData)
                }
            }
            // focused while recording: every key lands here, none runs its action
            Rectangle {
                visible: row.isRecording
                implicitWidth: hint.implicitWidth + Theme.space3 * 2
                implicitHeight: 26
                radius: Theme.radiusSm
                color: Theme.brandSoft
                border.color: Theme.brand
                Text { id: hint; anchors.centerIn: parent; text: "按下新快捷键, Esc 取消"; color: Theme.foreground; font.pixelSize: Theme.fontSmall }
                Item {
                    id: catcher
                    focus: row.isRecording
                    onActiveFocusChanged: if (!activeFocus && row.isRecording) group.recording = ""
                    Keys.onShortcutOverride: e => e.accepted = true
                    Keys.onPressed: e => {
                        e.accepted = true;
                        if (e.key === Qt.Key_Escape && !e.modifiers) {
                            group.recording = "";
                            return;
                        }
                        const k = Actions.sequenceFor(e.key, e.modifiers);
                        if (k)
                            group.record(row.modelData.id, k);
                    }
                }
                onVisibleChanged: if (visible) catcher.forceActiveFocus()
            }
            IconButton {
                iconName: "plus"
                tip: "添加快捷键"
                active: row.isRecording
                onClicked: { group.pending = null; group.recording = row.isRecording ? "" : row.modelData.id; }
            }
            IconButton {
                iconName: "rotate-ccw"
                tip: "恢复默认" + (row.modelData.defaults.length ? " (" + row.modelData.defaults.map(k => Actions.keyText(k)).join(", ") + ")" : "")
                opacity: row.modelData.customized ? 1 : 0
                enabled: row.modelData.customized
                onClicked: Actions.reset(row.modelData.id)
            }
        }
        // a conflict: which action has the key, and take it over or leave it
        RowLayout {
            visible: row.isPending
            Layout.fillWidth: true
            Layout.leftMargin: 16 + Theme.space3
            spacing: Theme.space2
            Icon { name: "triangle-alert"; size: 14; color: Theme.warning }
            Text {
                Layout.fillWidth: true
                text: row.isPending ? "「" + Actions.keyText(group.pending.key) + "」已经给了「" + group.pending.others.map(o => group.titleOf(o)).join("」「") + "」" : ""
                color: Theme.warning
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.Wrap
            }
            Button { size: "sm"; kind: "soft"; text: "改给这里"; onClicked: group.takeOver() }
            Button { size: "sm"; kind: "ghost"; text: "取消"; onClicked: group.pending = null }
        }
    }
}
