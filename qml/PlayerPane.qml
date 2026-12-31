// Video player, Bilibili-style: the picture fills the window edge to edge; a bottom PlayerBar and a small top
// title row fade in together over soft gradients on mouse move or a key, and out after 2 s idle with the cursor.
// While they show, bottom subtitles are lifted above the bar (libass line position, ASS styling untouched).
// Ctrl+wheel zooms the picture at the cursor (mpv video-zoom / video-pan), a drag pans it while zoomed, and a
// double click or Ctrl+0 puts it back, as in PotPlayer and mpv.net. 画质 picks a picture enhancement preset
// (番剧 / 真人 / 原画) and 音效 an audio preset (番剧 / 真人 / 环绕 / 原声), each remembered per kind of
// video (anime folders vs everything else).
import QtQuick
import QtQuick.Dialogs
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

FocusScope {
    id: pane
    required property var host
    property string path
    property bool active: visible
    property alias mpv: mpv
    property alias overlay: overlay
    property alias bar: bar
    property alias osd: osd
    property alias upNext: upNext
    property alias episodePopup: episodePopup
    property alias enhancePopup: enhancePopup
    property alias audioFxPopup: audioFxPopup
    property alias library: library
    property bool holdWhilePaused: true // controls stay while paused; the clean-picture shot turns it off
    property bool shotHold: App.shooting
    property bool autoNext: true
    property bool upNextDismissed: false
    readonly property var episodes: library.episodes
    readonly property int episodeIndex: {
        for (let i = 0; i < episodes.length; ++i)
            if (episodes[i].path === path)
                return i;
        return -1;
    }
    readonly property var episode: episodeIndex >= 0 ? episodes[episodeIndex] : null
    readonly property var nextEpisode: episodeIndex >= 0 && episodeIndex + 1 < episodes.length ? episodes[episodeIndex + 1] : null
    readonly property string fileName: path.split("/").pop()
    readonly property string titleText: episode ? App.dirOf(path).split("/").pop() + "  ·  " + episodeLabel(episode)
                                                : fileName
    // a container title (mkv "title") that is more than the file name
    readonly property string episodeTitle: {
        const t = mpv.mediaTitle || "";
        return t && t !== fileName && t !== fileName.replace(/\.[^.]+$/, "") ? t : "";
    }
    signal backRequested()
    signal fullscreenRequested()
    // the first decoded size of each file, for the window to fit it
    signal videoSizeKnown(size dims)

    // ---- zoom and pan of the picture ----
    property var view: ({ zoom: 0, panX: 0, panY: 0 })
    readonly property bool zoomed: view.zoom > 0
    property string sizedPath
    function applyView(v) {
        view = v;
        mpv.setOption("video-zoom", String(v.zoom));
        mpv.setOption("video-pan-x", String(v.panX));
        mpv.setOption("video-pan-y", String(v.panY));
    }
    function zoomBy(delta, px, py) {
        const v = App.videoZoomAt(view, delta, Qt.point(px, py), mpv.videoSize, Qt.size(width, height));
        applyView(v);
        osd.show("缩放 " + Math.round(Math.pow(2, v.zoom) * 100) + "%", v.zoom > 0 ? "zoom-in" : "zoom-out");
    }
    function resetView() {
        if (!zoomed)
            return;
        applyView({ zoom: 0, panX: 0, panY: 0 });
        osd.show("缩放 100%", "maximize");
    }

    function episodeLabel(e) { return e.special ? "SP" : e.episode >= 0 ? "第 " + e.episode + " 話" : e.name; }
    function saveProgress() {
        if (path && mpv.duration > 0)
            library.saveProgress(path, mpv.position, mpv.duration);
    }
    function openEpisode(delta) {
        const i = episodeIndex + delta;
        if (episodeIndex < 0 || i < 0 || i >= episodes.length) {
            osd.show(delta > 0 ? "已经是最后一集" : "已经是第一集", "");
            return;
        }
        playEpisode(i);
    }
    function playEpisode(i) {
        if (i === episodeIndex || i < 0 || i >= episodes.length)
            return;
        saveProgress();
        path = episodes[i].path;
    }
    function leave() {
        saveProgress();
        mpv.pause();
        backRequested();
    }
    function trackName(t) { return t ? (t.title || t.lang || "#" + t.id) : "关闭"; }
    function cycleTrack(kind, dir) {
        const list = kind === "sub" ? mpv.subtitleTracks : mpv.audioTracks;
        if (!list.length)
            return;
        const ids = kind === "sub" ? [-1].concat(list.map(t => t.id)) : list.map(t => t.id);
        let cur = ids.indexOf(-1);
        list.forEach(t => { if (t.selected) cur = ids.indexOf(t.id); });
        const next = ids[(cur + dir + ids.length) % ids.length];
        mpv.selectTrack(kind, next);
        osd.show((kind === "sub" ? "字幕  " : "音轨  ") + trackName(list.find(x => x.id === next)), kind === "sub" ? "captions" : "audio-lines");
    }
    function setVolume(v) {
        v = Math.max(0, Math.min(130, Math.round(v)));
        mpv.volume = v;
        mpv.muted = false;
        osd.show("音量 " + v + "%", v === 0 ? "volume-x" : v < 50 ? "volume-1" : "volume-2");
    }
    function setSpeed(s) {
        s = Math.max(0.25, Math.min(4, Math.round(s * 100) / 100));
        mpv.speed = s;
        osd.show(bar.speedText(s), "");
    }
    function seekBy(s) {
        mpv.seek(s, true, false);
        osd.show((s > 0 ? "+" : "") + s + " 秒", "");
    }
    function togglePlay() {
        osd.pulse(mpv.paused ? "play-fill" : "pause-fill");
        mpv.togglePause();
    }
    function screenshot() {
        const file = App.newScreenshotPath(fileName);
        mpv.command(["screenshot-to-file", file, "subtitles"]);
        host.toast("已截图: " + file.split("/").pop(), "success");
    }
    function clock(s) { return bar.clock(s, mpv.duration); }

    // ---- 画质增强 ----
    readonly property string videoKind: path ? App.videoKind(path) : ""
    readonly property var enhanceNames: ({ anime: "番剧增强", live: "真人增强", off: "原画" })
    readonly property var levelNames: ({ standard: "标准", high: "高" })
    readonly property var interpolationNames: ({ off: "关", x2: "2x", display: "满帧" })
    onVideoKindChanged: if (videoKind) {
        mpv.enhance = App.enhanceFor(videoKind);
        mpv.enhanceLevel = App.pictureFor(videoKind, "level");
        mpv.interpolation = App.pictureFor(videoKind, "interpolation");
        mpv.audioFx = App.audioFxFor(videoKind);
    }
    function setEnhance(preset) {
        App.setEnhanceFor(videoKind, preset);
        mpv.enhance = preset;
        osd.show("画质  " + enhanceNames[preset], "sparkles");
    }
    function setEnhanceLevel(level) {
        App.setPictureFor(videoKind, "level", level);
        mpv.enhanceLevel = level;
        osd.show("画质  " + enhanceNames[mpv.enhance] + " · " + levelNames[level], "sparkles");
    }
    function setInterpolation(mode) {
        App.setPictureFor(videoKind, "interpolation", mode);
        mpv.interpolation = mode;
        osd.show("补帧  " + interpolationNames[mode], "sparkles");
    }
    Connections {
        target: mpv
        function onInterpolationFellBack(message) { osd.show(message, "sparkles"); }
    }

    readonly property bool popupOpen: bar.popupOpen || episodePopup.opened || enhancePopup.opened || audioFxPopup.opened
    function closePopups() { bar.closePopups(); episodePopup.close(); enhancePopup.close(); audioFxPopup.close(); }

    onPathChanged: {
        upNextDismissed = false;
        if (zoomed)
            applyView({ zoom: 0, panX: 0, panY: 0 });
        if (!path) mpv.stop();
    }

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
                osd.show("从 " + pane.clock(Math.max(resume, position)) + " 继续播放", "");
            play();
        }
        onEndFile: reason => { if (reason === "eof") pane.saveProgress(); }
        onVideoSizeChanged: {
            if (videoSize.width > 0 && videoSize.height > 0 && pane.path && pane.sizedPath !== pane.path) {
                pane.sizedPath = pane.path;
                pane.videoSizeKnown(videoSize);
            }
        }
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

    // ---- subtitles above the bar: lift by how far the bar reaches into the picture ----
    property bool lifted: true
    readonly property real videoHeight: {
        const s = mpv.videoSize;
        return s.width > 0 && s.height > 0 ? Math.min(height, width * s.height / s.width) : height;
    }
    readonly property real subtitleLift: {
        if (!lifted || videoHeight <= 0)
            return 0;
        const videoBottom = (height + videoHeight) / 2;
        const barTop = height - bar.height - Theme.space2;
        return Math.max(0, videoBottom - barTop) / videoHeight;
    }
    onSubtitleLiftChanged: mpv.setSubtitleLift(subtitleLift)
    Connections {
        target: overlay
        function onShownChanged() { if (overlay.shown) pane.lifted = true; else liftDrop.restart(); }
    }
    Timer { id: liftDrop; interval: Theme.durBase; onTriggered: pane.lifted = overlay.shown } // after the fade

    MouseArea {
        id: pointer
        property point last
        property bool dragged: false
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.BackButton | Qt.ForwardButton
        cursorShape: pane.zoomed ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
        onPressed: m => { last = Qt.point(m.x, m.y); dragged = false; }
        onPositionChanged: m => {
            if (!pressed || !pane.zoomed)
                return;
            const dx = m.x - last.x, dy = m.y - last.y;
            if (!dragged && Math.abs(dx) + Math.abs(dy) < 4)
                return;
            dragged = true;
            last = Qt.point(m.x, m.y);
            pane.applyView(App.videoPanBy(pane.view, Qt.point(dx, dy), mpv.videoSize, Qt.size(pane.width, pane.height)));
        }
        onClicked: m => {
            if (m.button === Qt.BackButton) pane.openEpisode(-1);
            else if (m.button === Qt.ForwardButton) pane.openEpisode(1);
            else if (!dragged) pane.togglePlay();
        }
        // the first click already toggled: undo it, then reset the zoom, or go fullscreen when not zoomed
        onDoubleClicked: m => {
            if (m.button !== Qt.LeftButton)
                return;
            mpv.togglePause();
            if (pane.zoomed) pane.resetView(); else pane.fullscreenRequested();
        }
        onWheel: w => {
            const notches = (w.angleDelta.y || w.angleDelta.x) / 120;
            if (w.modifiers & Qt.ControlModifier)
                pane.zoomBy(notches * 0.3219, w.x, w.y); // log2(1.25) per notch, as the image viewer
            else
                pane.setVolume(mpv.volume + (notches > 0 ? 5 : -5));
        }
    }

    MediaOsd { id: osd; anchors.fill: parent }

    AutoHideOverlay {
        id: overlay
        timeout: 2000
        hold: pane.popupOpen || (mpv.paused && pane.holdWhilePaused) || pane.shotHold

        MediaScrim {
            edge: Qt.TopEdge
            anchors.top: parent.top
            width: parent.width
            height: 96
            strength: 0.7
        }
        MediaScrim {
            edge: Qt.BottomEdge
            anchors.bottom: parent.bottom
            width: parent.width
            height: 180
        }
        MediaTopBar {
            id: top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            window: pane.host
            title: pane.titleText
            subtitle: pane.episodeTitle
            showWindowButtons: !pane.host.fullscreen
            backTip: "返回 (Esc)"
            onBackRequested: pane.leave()
        }
        PlayerBar {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.space1
            playing: !mpv.paused
            position: mpv.position
            duration: mpv.duration
            buffered: mpv.bufferedRanges
            chapters: mpv.chapters
            volume: mpv.volume / 100
            maxVolume: 1.3
            muted: mpv.muted
            speed: mpv.speed
            audioTracks: mpv.audioTracks
            subtitleTracks: mpv.subtitleTracks
            subtitleLoadText: "加载字幕…"
            fullscreen: pane.host.fullscreen
            hasNext: pane.nextEpisode !== null
            nextTip: pane.nextEpisode ? "下一集  " + pane.episodeLabel(pane.nextEpisode) + " (N)" : "下一集"
            previewDelegate: framePreview
            onPlayPauseRequested: pane.togglePlay()
            onSeekRequested: s => mpv.seek(s, false, !bar.seeking)
            onVolumeRequested: v => pane.setVolume(v * 100)
            onMuteRequested: m => { mpv.muted = m; osd.show(m ? "静音" : "取消静音", m ? "volume-x" : "volume-2"); }
            onSpeedRequested: s => pane.setSpeed(s)
            onTrackSelected: (kind, id) => mpv.selectTrack(kind === "subtitle" ? "sub" : "audio", id)
            onFullscreenRequested: pane.fullscreenRequested()
            onNextRequested: pane.openEpisode(1)
            onSubtitleLoadRequested: subDialog.open()

            MediaTextButton {
                id: enhanceButton
                text: mpv.enhance === "off" ? "画质" : pane.enhanceNames[mpv.enhance]
                active: enhancePopup.opened
                onClicked: enhancePopup.toggle()
            }
            MediaTextButton { id: audioFxButton; text: audioFxPopup.label; active: audioFxPopup.opened; onClicked: audioFxPopup.toggle() }
            MediaTextButton {
                id: episodeButton
                visible: pane.episodes.length > 1 && pane.episodeIndex >= 0
                text: "选集"
                active: episodePopup.opened
                onClicked: episodePopup.toggle()
            }
            settingsContent: MediaOptionList {
                title: "播放完毕"
                align: Text.AlignLeft
                minWidth: 160
                model: [{ text: "自动播放下一集", value: true }, { text: "暂停在结尾", value: false }]
                current: pane.autoNext
                onPicked: v => pane.autoNext = v
            }
        }
        MediaPopup {
            id: enhancePopup
            trigger: enhanceButton
            bounds: bar
            // 画质 | 强度 (番剧 only: Anime4K VL) | 补帧 (bundled RIFE only); a pick keeps the popup open, so the
            // columns can be combined
            Row {
                spacing: Theme.space2
                MediaOptionList {
                    title: mpv.enhanceInfo || "画质增强"
                    align: Text.AlignLeft
                    minWidth: 160
                    model: ["anime", "live", "off"].map(p => ({ text: pane.enhanceNames[p], value: p }))
                    current: mpv.enhance
                    onPicked: v => pane.setEnhance(v)
                }
                MediaOptionList {
                    visible: mpv.enhance === "anime"
                    title: "强度"
                    align: Text.AlignLeft
                    model: ["standard", "high"].map(l => ({ text: pane.levelNames[l], value: l }))
                    current: mpv.enhanceLevel
                    onPicked: v => pane.setEnhanceLevel(v)
                }
                MediaOptionList {
                    visible: mpv.interpolationAvailable
                    title: mpv.interpolationInfo ? "补帧  " + mpv.interpolationInfo : "补帧"
                    align: Text.AlignLeft
                    minWidth: 120
                    model: ["off", "x2", "display"].map(m => ({ text: pane.interpolationNames[m], value: m }))
                    current: mpv.interpolation
                    onPicked: v => pane.setInterpolation(v)
                }
            }
        }
        AudioFxPopup { id: audioFxPopup; trigger: audioFxButton; bounds: bar; mpv: pane.mpv; kind: pane.videoKind; osd: pane.osd }
        MediaPopup {
            id: episodePopup
            trigger: episodeButton
            bounds: bar
            MediaEpisodeGrid {
                columns: 6
                current: pane.episodeIndex
                model: pane.episodes.map(e => ({
                    label: e.special ? "SP" : String(e.episode),
                    title: pane.episodeLabel(e) + (e.finished ? "  ·  已看完" : e.position > 5 ? "  ·  看到 " + bar.clock(e.position, e.duration) : ""),
                    progress: e.duration > 0 ? e.position / e.duration : 0,
                    finished: e.finished
                }))
                onPicked: i => { episodePopup.close(); pane.playEpisode(i); }
            }
        }
    }

    // the hover preview over the seek bar: a keyframe from a private headless mpv (SeekPreview), time below it
    Component {
        id: framePreview
        Rectangle {
            property real time
            property string chapter
            readonly property real step: Math.max(1, mpv.duration / 200)
            readonly property size vs: mpv.videoSize
            width: 176
            height: vs.width > 0 ? Math.round(width * vs.height / vs.width) : 99
            radius: Theme.radiusSm
            color: Theme.mediaSurface
            border.color: Theme.mediaTrack
            clip: true
            Image {
                anchors.fill: parent
                anchors.margins: 2
                asynchronous: true
                cache: false
                retainWhileLoading: true
                fillMode: Image.PreserveAspectCrop
                source: pane.path ? MiteMiteImages.frameUrl(pane.path, Math.floor(parent.time / parent.step) * parent.step, 176) : ""
            }
        }
    }

    // Bilibili's 即将播放: bottom right, above the bar while it shows
    MediaUpNextChip {
        id: upNext
        anchors.right: parent.right
        anchors.rightMargin: Theme.space4
        y: parent.height - height - (overlay.shown ? bar.height + Theme.space3 : Theme.space5)
        Behavior on y { enabled: !Theme.reducedMotion; NumberAnimation { duration: Theme.durBase; easing.type: Easing.OutCubic } }
        readonly property real lead: Math.min(20, Math.max(5, mpv.duration * 0.1))
        shown: pane.autoNext && !pane.upNextDismissed && pane.nextEpisode !== null && mpv.duration > 0
               && (mpv.eofReached || mpv.duration - mpv.position <= lead)
               && !pane.popupOpen // never over an open popup
        title: pane.nextEpisode ? pane.episodeLabel(pane.nextEpisode) : ""
        counting: mpv.eofReached
        onClicked: pane.openEpisode(1)
        onCancelled: pane.upNextDismissed = true
    }

    FileDialog {
        id: subDialog
        title: "加载字幕"
        currentFolder: pane.path ? App.toUrl(App.dirOf(pane.path)) : ""
        nameFilters: ["字幕 (*.ass *.ssa *.srt *.vtt *.sub *.sup *.idx)", "全部文件 (*)"]
        onAccepted: {
            mpv.addSubtitle(App.toLocalPath(selectedFile));
            osd.show("已加载字幕  " + App.toLocalPath(selectedFile).split("/").pop(), "captions");
        }
    }

    component Key: Shortcut {
        enabled: pane.active && !subDialog.visible
        Component.onCompleted: activated.connect(overlay.wake) // every key shows the bar with its effect
    }
    Key { sequence: "Space"; onActivated: pane.togglePlay() }
    Key { sequence: "Left"; onActivated: pane.seekBy(-5) }
    Key { sequence: "Right"; onActivated: pane.seekBy(5) }
    Key { sequence: "Shift+Left"; onActivated: pane.seekBy(-60) }
    Key { sequence: "Shift+Right"; onActivated: pane.seekBy(60) }
    Key { sequence: "Up"; onActivated: pane.setVolume(mpv.volume + 5) }
    Key { sequence: "Down"; onActivated: pane.setVolume(mpv.volume - 5) }
    Key { sequence: "M"; onActivated: bar.muteRequested(!mpv.muted) }
    Key { sequences: ["Ctrl+=", "Ctrl++"]; onActivated: pane.zoomBy(0.3219, pane.width / 2, pane.height / 2) }
    Key { sequence: "Ctrl+-"; onActivated: pane.zoomBy(-0.3219, pane.width / 2, pane.height / 2) }
    Key { sequence: "Ctrl+0"; onActivated: pane.resetView() }
    Key { sequence: "["; onActivated: pane.setSpeed(mpv.speed - 0.1) }
    Key { sequence: "]"; onActivated: pane.setSpeed(mpv.speed + 0.1) }
    Key { sequence: "Backspace"; onActivated: pane.setSpeed(1) }
    Key { sequence: "J"; onActivated: pane.cycleTrack("sub", 1) }
    Key { sequence: "Shift+J"; onActivated: pane.cycleTrack("sub", -1) }
    Key { sequence: "A"; onActivated: pane.cycleTrack("audio", 1) }
    Key { sequence: "S"; onActivated: pane.screenshot() }
    Key { sequence: "N"; onActivated: pane.openEpisode(1) }
    Key { sequence: "P"; onActivated: pane.openEpisode(-1) }
    Key { sequence: "."; onActivated: mpv.stepFrame(false) }
    Key { sequence: ","; onActivated: mpv.stepFrame(true) }
    Key {
        sequence: "Esc"
        onActivated: {
            if (pane.popupOpen) pane.closePopups();
            else if (pane.host.fullscreen) pane.fullscreenRequested();
            else pane.leave();
        }
    }
}
