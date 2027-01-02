// 设置: groups on the left, the picked group on the right. The groups are the SettingsGroup*.qml files of this
// module (App.settingsGroupFiles), each a SettingsSection that names its own title, icon and order
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

FocusScope {
    id: pane
    property string current: "" // a group's title; empty: the first
    property var groups: [] // the loaded SettingsSections, by order
    // the groups load when the page is first shown: building them (快捷键 lists every action) took about half of
    // the window's first frame on a start that opens a video (#83)
    property bool opened: false
    onVisibleChanged: if (visible) opened = true
    function collect() {
        const out = [];
        for (let i = 0; i < loaders.count; ++i) {
            const g = loaders.itemAt(i) ? loaders.itemAt(i).item : null;
            if (g && g.available)
                out.push(g);
        }
        groups = out.sort((a, b) => a.order - b.order || a.title.localeCompare(b.title));
    }
    readonly property var shown: groups.find(g => g.title === current) || groups[0] || null

    function show(title) { current = title || ""; }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 200
            color: Theme.sidebar
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.space3
                spacing: 2
                Repeater {
                    model: pane.groups
                    SidebarItem {
                        required property var modelData
                        text: modelData.title
                        iconName: modelData.iconName
                        selected: pane.shown === modelData
                        onClicked: pane.current = modelData.title
                    }
                }
                Item { Layout.fillHeight: true }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Theme.border }
        Item {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            Repeater {
                id: loaders
                model: App.settingsGroupFiles()
                onItemAdded: pane.collect()
                Loader {
                    required property string modelData
                    anchors.fill: parent
                    active: pane.opened
                    source: modelData
                    visible: item !== null && pane.shown === item
                    onLoaded: pane.collect()
                }
            }
        }
    }
}
