// 离线精修: hx-refine (tools/hx-refine) renders the file in the background, paused while anything plays; when it is
// done the refined video is added as a second video track (video-add select: audio, subtitles and position stay) and
// toggle() switches between it and the original. Nothing here can stop the original from playing: hx-refine missing,
// failing or writing a broken file only shows in `badge` and the menu
//   RefineTrack { pane: pane; mpv: mpv }
import QtQuick
import HxMiteMite.Core

Item {
    id: root
    required property var pane
    required property var mpv
    readonly property alias job: refiner // OfflineRefine: available, state, progress, message, finalPath
    property bool wanted: true // the user's choice for this file: refined when there is one
    property int track: -1     // mpv's id of the added refined track
    property int original: -1
    property bool pending: false
    readonly property bool active: track >= 0 && root.mpv.videoTracks.some(t => t.id === track && t.selected)
    readonly property string badge: active ? "离线精修画质"
        : refiner.state === "queued" ? "离线精修 排队中"
        : refiner.state === "running" ? "离线精修 " + Math.round(refiner.progress * 100) + "%"
        : refiner.state === "paused" ? "离线精修 " + Math.round(refiner.progress * 100) + "% (播放时暂停)" : ""
    // the 离线精修 row of the menu
    readonly property string menuText: !refiner.available ? "离线精修此视频 (未安装 hx-refine)"
        : refiner.state === "done" ? "离线精修 已完成"
        : refiner.state === "failed" ? "离线精修此视频 (上次失败: " + refiner.message.slice(0, 40) + ")"
        : badge || "离线精修此视频"
    readonly property bool canEnqueue: refiner.available && ["none", "failed", "cancelled"].includes(refiner.state)

    OfflineRefine { id: refiner; path: root.pane.path; playing: root.pane.path !== "" && !root.mpv.paused }

    function reset() {
        track = -1;
        original = -1;
        pending = false;
        wanted = true;
    }
    function enqueue() {
        wanted = true;
        refiner.enqueue();
        root.pane.osd.show("离线精修 已排队, 不播放时在后台渲染", "sparkles");
    }
    function add() {
        if (!refiner.finalPath || track >= 0 || pending || root.pane.loading)
            return;
        const sel = root.mpv.videoTracks.find(t => t.selected);
        original = sel ? sel.id : -1;
        pending = true;
        giveUp.restart();
        root.mpv.command(["video-add", refiner.finalPath, "select", "离线精修"]);
    }
    function toggle() {
        if (track < 0) {
            wanted = true;
            add();
            return;
        }
        wanted = !active;
        if (wanted)
            root.mpv.selectTrack("video", track);
        else if (original >= 0)
            root.mpv.selectTrack("video", original);
        root.pane.osd.show(wanted ? "离线精修画质" : "播放原片", "sparkles");
    }

    // a video-add that never shows up (a broken file) leaves the original playing
    Timer { id: giveUp; interval: 5000; onTriggered: root.pending = false }
    Connections {
        target: root.mpv
        function onTracksChanged() {
            if (!root.pending)
                return;
            const t = root.mpv.videoTracks.find(v => v.external && v.id !== root.original);
            if (!t)
                return;
            root.pending = false;
            root.track = t.id;
            if (root.active)
                root.pane.osd.show("已切到离线精修画质 (右键 画面 → 播放离线精修版 可切回原片)", "sparkles");
        }
        // after the pane's own fileLoaded handler has cleared loading
        function onFileLoaded() { if (root.wanted) Qt.callLater(root.add); }
    }
    Connections {
        target: refiner
        function onStateChanged() { if (refiner.finalPath && root.wanted) root.add(); }
        function onEnqueueFailed(message) { root.pane.host.toast("离线精修没能排队: " + message, "error", 6000); }
    }
}
