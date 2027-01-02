// 设置: HX-UI-Qt's SettingsPage (Codex settings: the section list with 搜索设置 on the left, the picked section's
// groups in a capped column on the right, a search across every row). The sections are the SettingsGroup*.qml files
// of this module (App.settingsGroupFiles), each a SettingsSection that names its own title, icon and order
import QtQuick
import HxUi
import HxMiteMite.App

FocusScope {
    id: pane
    property string current: "" // a section's title; empty: the first
    property var groups: [] // the built SettingsSections, by order
    // the sections are built when the page is first shown: building them (快捷键 lists every action) took about half
    // of the window's first frame on a start that opens a video (#83)
    property bool opened: false
    readonly property var shown: groups.find(g => g.title === current) || groups[0] || null
    readonly property alias page: page

    function show(title) {
        current = title || "";
        sync();
    }
    function sync() {
        const i = groups.indexOf(shown);
        if (i >= 0)
            page.currentIndex = i;
    }
    // every section file is made once, sorted by its order and then handed to the page's column in that order
    function build() {
        const made = [];
        for (const f of App.settingsGroupFiles()) {
            const c = Qt.createComponent(f);
            if (c.status !== Component.Ready) {
                console.warn("settings:", f, c.errorString());
                continue;
            }
            const g = c.createObject(pane); // pane stays its QObject parent (ownership); the page's column its visual one
            if (g && g.available !== false)
                made.push(g);
            else if (g)
                g.destroy();
        }
        made.sort((a, b) => a.order - b.order || a.title.localeCompare(b.title));
        const column = anchor.parent; // the page's section column
        made.forEach(g => g.parent = column);
        groups = made;
        sync();
    }
    onVisibleChanged: if (visible && !opened) { opened = true; build(); }

    SettingsPage {
        id: page
        anchors.fill: parent
        maxContentWidth: 760
        onCurrentIndexChanged: if (pane.groups[currentIndex]) pane.current = pane.groups[currentIndex].title
        // only marks the column the built sections go into; no filter(), so the page does not list it
        Item { id: anchor; visible: false; width: 0; height: 0 }
    }
}
