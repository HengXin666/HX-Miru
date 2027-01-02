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
    // the sections are built when the page is first asked for: building them (快捷键 lists every action) took about
    // half of the window's first frame on a start that opens a video (#83). Inside Main's PageHost they are
    // incubated off the frame, one file after another in the slices the window gives incubation, so the switch
    // into 设置 never waits on them; at once where the host is synchronous (shots, the self-test) or there is none
    property bool opened: false
    readonly property bool built: opened && pending === 0
    property int pending: 0
    property var waiting: [] // [title, fn] asked before the sections were there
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
    // fn(section) now if the sections are built, else once they are
    function withGroup(title, fn) {
        if (built) {
            const g = groups.find(x => x.title === title);
            if (g)
                fn(g);
        } else {
            waiting = waiting.concat([[title, fn]]);
        }
    }
    function hostIsAsync() {
        let p = parent;
        while (p && p.pageHostSlot !== true)
            p = p.parent;
        return !!p && p.host.asynchronous && !!pane.Window.window;
    }
    // every section file is made once, sorted by its order and then handed to the page's column in that order
    function build() {
        opened = true;
        const files = App.settingsGroupFiles();
        const made = [];
        const async = hostIsAsync();
        pending = files.length;
        const done = () => {
            if (--pending > 0)
                return;
            made.sort((a, b) => a.order - b.order || a.title.localeCompare(b.title));
            const column = anchor.parent; // the page's section column
            made.forEach(g => g.parent = column);
            groups = made;
            sync();
            const w = waiting;
            waiting = [];
            w.forEach(x => withGroup(x[0], x[1]));
        };
        const take = g => {
            if (g && g.available !== false)
                made.push(g);
            else if (g)
                g.destroy();
        };
        for (const f of files) {
            const c = Qt.createComponent(f);
            if (c.status !== Component.Ready) {
                console.warn("settings:", f, c.errorString());
                done();
                continue;
            }
            // pane stays its QObject parent (ownership); the page's column its visual one
            const inc = c.incubateObject(pane, { visible: false }, async ? Qt.Asynchronous : Qt.Synchronous);
            const finish = () => {
                if (inc.status === Component.Ready)
                    take(inc.object); // shown by the page once in its column (SettingsPage.refresh)
                done();
            };
            if (inc.status === Component.Loading)
                inc.onStatusChanged = st => { if (st !== Component.Loading) finish(); };
            else
                finish();
        }
    }
    Component.onCompleted: if (visible || hostIsAsync()) build()
    onVisibleChanged: if (visible && !opened) build()

    SettingsPage {
        id: page
        anchors.fill: parent
        maxContentWidth: 760
        onCurrentIndexChanged: if (pane.groups[currentIndex]) pane.current = pane.groups[currentIndex].title
        // only marks the column the built sections go into; no filter(), so the page does not list it
        Item { id: anchor; visible: false; width: 0; height: 0 }
    }
}
