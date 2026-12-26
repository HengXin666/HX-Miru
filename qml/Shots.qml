// Shot script for --screenshot-all: which view each shot shows, over the fixtures in App.shotDataDir
import QtQuick
import HxUi
import HxMiru.App

QtObject {
    id: shots
    required property var win
    readonly property string data: App.shotDataDir
    property Timer later: Timer { property var job; onTriggered: job() }

    function list() {
        const views = [
            { name: "viewer", wait: 1600 },
            { name: "viewer-info", wait: 1200 },
            { name: "grid", wait: 1800 },
            { name: "classify", wait: 1200 },
            { name: "player", wait: 3800 },
            { name: "anime", wait: 2200 }
        ];
        const out = [];
        ["dark", "light"].forEach((theme, t) => views.forEach((v, i) => out.push({
            file: theme + "-" + String(t * views.length + i + 1).padStart(2, "0") + "-" + v.name, theme: theme, view: v.name, wait: v.wait
        })));
        return out;
    }
    function after(ms, job) {
        later.stop();
        later.interval = ms;
        later.job = job;
        later.start();
    }
    function prepare(s) {
        Theme.mode = s.theme;
        win.clearToasts();
        win.viewer.infoShown = false;
        switch (s.view) {
        case "viewer":
        case "viewer-info":
            win.showImage(data + "/photos/03-晚霞.jpg");
            win.viewer.infoShown = s.view === "viewer-info";
            break;
        case "grid":
            win.openFolder(data + "/photos");
            after(600, () => { win.grid.grid.select(1, 0); win.grid.grid.select(4, Qt.ControlModifier); win.grid.grid.select(6, Qt.ControlModifier); });
            break;
        case "classify":
            win.openFolder(data + "/mixed");
            after(400, () => win.classify.show(data + "/mixed"));
            break;
        case "player":
            win.playVideo(data + "/anime/魔法少女テスト/[Miru] 魔法少女テスト - 01 [1080p].mkv");
            after(1600, () => { win.player.mpv.pause(); win.player.mpv.seek(6.2, false, true); win.player.overlay.wake(); });
            break;
        case "anime":
            App.animeRoot = data + "/anime";
            win.showAnime();
            break;
        }
    }
    function finish(s) {
        if (s.view === "classify")
            win.classify.close();
        if (s.view === "player") {
            win.player.saveProgress();
            win.back();
        }
    }
}
