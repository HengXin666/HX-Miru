// Video player: MpvItem fills the window; Qt draws over the video only inside the auto-hiding overlay
import QtQuick
import QtQuick.Dialogs
import HxUi
import HxMiru.Core
import HxMiru.App

FocusScope {
    id: pane
    required property var host
    property string path
    property bool active: visible
    property alias mpv: mpv
    property alias overlay: overlay
    property alias bar: bar
    readonly property var episodes: library.episodes
    readonly property int episodeIndex: {
        for (let i = 0; i < episodes.length; ++i)
            if (episodes[i].path === path)
                return i;
        return -1;
    }
    signal backRequested()
    signal fullscreenRequested()

    function saveProgress() {
        if (path && mpv.duration > 0)
            library.saveProgress(path, mpv.position, mpv.duration);
    }
    function openEpisode(delta) {
        const i = episodeIndex + delta;
        if (episodeIndex < 0 || i < 0 || i >= episodes.length) {
            host.toast(delta > 0 ? "已经是最后一集" : "已经是第一集", "info");
            return;
        }
        saveProgress();
        path = episodes[i].path;
    }
    function leave() {
        saveProgress();
        mpv.pause();
        backRequested();
    }
    function cycleTrack(kind, dir) {
        const list = kind === "sub" ? mpv.subtitleTracks : mpv.audioTracks;
        if (!list.length)
            return;
        const ids = kind === "sub" ? [-1].concat(list.map(t => t.id)) : list.map(t => t.id);
        let cur = ids.indexOf(-1);
        list.forEach(t => { if (t.selected) cur = ids.indexOf(t.id); });
        const next = ids[(cur + dir + ids.length) % ids.length];
        mpv.selectTrack(kind, next);
        const t = list.find(x => x.id === next);
        host.toast((kind === "sub" ? "字幕: " : "音轨: ") + (t ? (t.title || t.lang || "#" + t.id) : "关闭"), "info", 1600);
    }
    function screenshot() {
        const file = App.newScreenshotPath(path.split("/").pop());
        mpv.command(["screenshot-to-file", file, "subtitles"]);
        host.toast("已截图: " + file.split("/").pop(), "success");
    }
    function clock(s) { return HxUtil.formatDuration(s, s); }

    onPathChanged: if (!path) mpv.stop()

    Rectangle { anchors.fill: parent; color: "black" } // letterbox; video pixels are never themed
    MpvItem {
        id: mpv
        anchors.fill: parent
        path: pane.path
        onFileLoaded: {
            const resume = library.resumePosition(pane.path);
            if (resume > 5 && Math.abs(position - resume) > 2)
                seek(resume, false, true);
            if (resume > 5 || position > 5)
                pane.host.toast("从 " + pane.clock(Math.max(resume, position)) + " 继续", "info", 2600);
            play();
        }
        onEndFile: reason => { if (reason === "eof") pane.saveProgress(); }
        onErrorOccurred: msg => {
            if (msg.indexOf("audio") >= 0)
                pane.host.toast("没有可用的音频输出, 只放画面", "warning");
            else
                pane.host.toast("播放出错: " + msg, "error");
        }
    }
    AnimeLibrary { id: library; folder: pane.path ? App.dirOf(pane.path) : "" }
    // a few seconds between saves; runs only while playing
    Timer { interval: 5000; repeat: true; running: pane.visible && !mpv.paused && pane.path !== ""; onTriggered: pane.saveProgress() }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.BackButton | Qt.ForwardButton
        onClicked: m => {
            if (m.button === Qt.BackButton) pane.openEpisode(-1);
            else if (m.button === Qt.ForwardButton) pane.openEpisode(1);
            else mpv.togglePause();
        }
        onDoubleClicked: m => { if (m.button === Qt.LeftButton) { mpv.togglePause(); pane.fullscreenRequested(); } }
        onWheel: w => { mpv.volume = Math.max(0, Math.min(130, mpv.volume + (w.angleDelta.y > 0 ? 5 : -5))); overlay.wake(); }
    }

    AutoHideOverlay {
        id: overlay
        hold: mpv.paused || bar.menuOpen || App.shooting
        Rectangle {
            id: top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: titleBar.implicitHeight
            color: Qt.rgba(Theme.background.r, Theme.background.g, Theme.background.b, 0.86)
            visible: !pane.host.fullscreen || overlay.shown
            TitleBar {
                id: titleBar
                anchors.fill: parent
                window: pane.host
                text: (pane.episodeIndex >= 0 ? (pane.episodeIndex + 1) + " / " + pane.episodes.length + "  ·  " : "") + (mpv.mediaTitle || pane.path.split("/").pop())
                leading: [IconButton { iconName: "arrow-left"; tip: "返回 (Esc)"; onClicked: pane.leave() }]
            }
        }
        MediaControlBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.space3
            playing: !mpv.paused
            position: mpv.position
            duration: mpv.duration
            buffered: mpv.bufferedRanges
            chapters: mpv.chapters
            volume: mpv.volume / 100
            muted: mpv.muted
            speed: mpv.speed
            audioTracks: mpv.audioTracks
            subtitleTracks: mpv.subtitleTracks
            subtitleLoadText: "加载字幕…"
            fullscreen: pane.host.fullscreen
            hasPrevious: pane.episodeIndex > 0
            hasNext: pane.episodeIndex >= 0 && pane.episodeIndex + 1 < pane.episodes.length
            onPlayPauseRequested: mpv.togglePause()
            onSeekRequested: s => mpv.seek(s, false, !bar.seeking)
            onVolumeRequested: v => { mpv.volume = v * 100; mpv.muted = false; }
            onMuteRequested: m => mpv.muted = m
            onSpeedRequested: s => mpv.speed = s
            onTrackSelected: (kind, id) => mpv.selectTrack(kind === "subtitle" ? "sub" : "audio", id)
            onFullscreenRequested: pane.fullscreenRequested()
            onPreviousRequested: pane.openEpisode(-1)
            onNextRequested: pane.openEpisode(1)
            onSubtitleLoadRequested: subDialog.open()
        }
    }

    FileDialog {
        id: subDialog
        title: "加载字幕"
        currentFolder: pane.path ? App.toUrl(App.dirOf(pane.path)) : ""
        nameFilters: ["字幕 (*.ass *.ssa *.srt *.vtt *.sub *.sup *.idx)", "全部文件 (*)"]
        onAccepted: {
            mpv.addSubtitle(App.toLocalPath(selectedFile));
            pane.host.toast("已加载字幕: " + App.toLocalPath(selectedFile).split("/").pop(), "success");
        }
    }

    component Key: Shortcut {
        enabled: pane.active && !subDialog.visible
        Component.onCompleted: activated.connect(overlay.wake) // every key shows the bar with its effect
    }
    Key { sequence: "Space"; onActivated: mpv.togglePause() }
    Key { sequence: "Left"; onActivated: mpv.seek(-5, true, false) }
    Key { sequence: "Right"; onActivated: mpv.seek(5, true, false) }
    Key { sequence: "Shift+Left"; onActivated: mpv.seek(-60, true, false) }
    Key { sequence: "Shift+Right"; onActivated: mpv.seek(60, true, false) }
    Key { sequence: "Up"; onActivated: mpv.volume = Math.min(130, mpv.volume + 5) }
    Key { sequence: "Down"; onActivated: mpv.volume = Math.max(0, mpv.volume - 5) }
    Key { sequence: "M"; onActivated: mpv.muted = !mpv.muted }
    Key { sequence: "["; onActivated: mpv.speed = Math.max(0.25, Math.round((mpv.speed - 0.1) * 100) / 100) }
    Key { sequence: "]"; onActivated: mpv.speed = Math.min(4, Math.round((mpv.speed + 0.1) * 100) / 100) }
    Key { sequence: "Backspace"; onActivated: mpv.speed = 1 }
    Key { sequence: "J"; onActivated: pane.cycleTrack("sub", 1) }
    Key { sequence: "Shift+J"; onActivated: pane.cycleTrack("sub", -1) }
    Key { sequence: "A"; onActivated: pane.cycleTrack("audio", 1) }
    Key { sequence: "S"; onActivated: pane.screenshot() }
    Key { sequence: "N"; onActivated: pane.openEpisode(1) }
    Key { sequence: "P"; onActivated: pane.openEpisode(-1) }
    Key { sequence: "."; onActivated: mpv.stepFrame(false) }
    Key { sequence: ","; onActivated: mpv.stepFrame(true) }
    Key { sequence: "Esc"; onActivated: pane.host.fullscreen ? pane.fullscreenRequested() : pane.leave() }
}
