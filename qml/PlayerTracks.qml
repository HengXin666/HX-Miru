// 字幕与音轨 for PlayerPane: subtitle delay (Z / Shift+Z, 100 ms), size (G / Shift+G) and position (R / Shift+R)
// with the value on the OSD and Shift+Backspace to put all three back; subtitle and audio files dropped on the
// window or picked in a dialog join the tracks; and 按番剧记住: the audio and subtitle track, subtitle delay, volume
// and speed picked in one episode are remembered for its folder and applied when the next one loads (设置 → 字幕).
// Size and position are App settings for every video; the delay belongs to the file and, remembered, to the series.
import QtQuick
import QtQuick.Dialogs
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

Item {
    id: root
    required property var pane
    readonly property var mpv: pane.mpv
    readonly property var osd: pane.osd
    readonly property bool dialogOpen: audioDialog.visible

    // ---- delay, size, position ----
    function seconds(d) { return String(Number(d.toFixed(3))); }
    function delayText(d) {
        return Math.abs(d) < 0.0005 ? "字幕延迟 0 秒" : "字幕延迟 " + (d > 0 ? "+" : "−") + seconds(Math.abs(d)) + " 秒";
    }
    function offsetText(p) { return p === 0 ? "字幕位置 默认" : "字幕位置 " + (p > 0 ? "上移 " : "下移 ") + Math.abs(p) + "%"; }
    function scaleText(s) { return "字幕字号 " + Math.round(s * 100) + "%"; }
    function setDelay(d) {
        d = Math.round(d * 1000) / 1000;
        mpv.subtitleDelay = d;
        osd.show(delayText(d), "timer");
    }
    function adjustDelay(step) { setDelay(mpv.subtitleDelay + step); }
    function adjustScale(step) {
        App.subtitleScale = Math.round((App.subtitleScale + step) * 100) / 100;
        osd.show(scaleText(App.subtitleScale), "captions");
    }
    function adjustOffset(step) {
        App.subtitleOffset = App.subtitleOffset + step;
        osd.show(offsetText(App.subtitleOffset), step > 0 ? "arrow-up" : "arrow-down");
    }
    function resetSubtitles() {
        mpv.subtitleDelay = 0;
        App.subtitleScale = 1;
        App.subtitleOffset = 0;
        osd.show("字幕已复位  延迟 0 · 字号 100% · 位置默认", "rotate-ccw");
    }

    // sub-scale is only written once it differs from 1 or was changed here, so an mpv.conf sub-scale stays
    property bool scaleTouched: false
    function applyStyle() {
        mpv.setSubtitleOffset(App.subtitleOffset);
        if (scaleTouched || Math.abs(App.subtitleScale - 1) > 0.001) {
            scaleTouched = true;
            mpv.setSubtitleScale(App.subtitleScale);
        }
    }
    Component.onCompleted: applyStyle()
    Connections { target: App; function onSettingsChanged() { root.applyStyle(); } }

    // ---- external files ----
    readonly property var subtitleRe: /\.(ass|ssa|srt|vtt|sup|idx|sub)$/i
    readonly property var audioRe: /\.(mka|flac|aac|ac3|eac3|dts|opus|ogg|m4a|mp3|wav|thd)$/i
    function kindOf(file) { return subtitleRe.test(file) ? "sub" : audioRe.test(file) ? "audio" : ""; }
    // loads a subtitle or audio file into the playing video by its suffix; false for any other file. only: "sub" or
    // "audio" refuses the other kind
    function loadFile(file, only) {
        const kind = kindOf(file);
        if (only && kind !== only)
            return false;
        const name = file.split("/").pop();
        if (kind === "sub") {
            mpv.addSubtitle(file);
            osd.show("已加载字幕  " + name, "captions");
        } else if (kind === "audio") {
            mpv.addAudio(file);
            osd.show("已加载音轨  " + name, "audio-lines");
        }
        return kind !== "";
    }
    function openAudioDialog() { audioDialog.open(); }
    // the bar's track menus: the playing one ticked (the colour alone was easy to miss)
    function menuTracks(list) {
        return list.map(t => Object.assign({}, t, { title: (t.selected ? "✓ " : "\u2003") + (t.title || "#" + t.id) }));
    }

    FileDialog {
        id: audioDialog
        title: "加载外挂音轨"
        currentFolder: root.pane.path ? App.toUrl(App.dirOf(root.pane.path)) : ""
        nameFilters: ["音轨 (*.mka *.flac *.aac *.ac3 *.eac3 *.dts *.opus *.ogg *.m4a *.mp3 *.wav *.thd)", "全部文件 (*)"]
        onAccepted: root.loadFile(App.toLocalPath(selectedFile))
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onEntered: d => {
            d.accepted = d.hasUrls && d.urls.some(u => root.kindOf(App.toLocalPath(u)) !== "");
        }
        onDropped: d => {
            let any = false;
            d.urls.forEach(u => { any = root.loadFile(App.toLocalPath(u)) || any; });
            if (any)
                d.acceptProposedAction();
        }
    }
    Rectangle {
        visible: drop.containsDrag
        anchors.fill: parent
        anchors.margins: Theme.space4
        radius: Theme.radiusLg
        color: "#66000000"
        border.color: Theme.brand
        border.width: 2
        Text {
            anchors.centerIn: parent
            text: "松开加载字幕 / 音轨"
            color: "white"
            font.pixelSize: Theme.fontTitle
        }
    }

    // ---- 按番剧记住 ----
    SeriesMemory { id: memory }
    property string memoryPath: "" // the file whose memory was applied; only then are changes remembered
    property var last: ({})        // what was remembered or applied last, so an unchanged value writes nothing
    function selected(list) {
        const t = list.find(x => x.selected);
        return t ? t : null;
    }
    function trackKey(t) { return t ? (t.lang || "") + "|" + (t.title || "") + "|" + !!t.external : "off"; }
    function applyMemory() {
        memoryPath = "";
        settle.stop();
        if (!App.rememberSeries || !pane.path)
            return;
        const m = memory.recall(pane.path);
        if (m.audio) {
            const id = memory.pickTrack(mpv.audioTracks, m.audio);
            if (id > 0)
                mpv.selectTrack("audio", id);
        }
        if (m.sub) {
            const id = memory.pickTrack(mpv.subtitleTracks, m.sub);
            if (id !== 0)
                mpv.selectTrack("sub", id);
        }
        if (m.subDelay !== undefined)
            mpv.subtitleDelay = m.subDelay;
        if (m.volume !== undefined)
            mpv.volume = m.volume;
        if (m.speed !== undefined)
            mpv.speed = m.speed;
        settle.restart();
    }
    // mpv reports the applied values a moment later; what it reports after that is the user's doing
    Timer {
        id: settle
        interval: 600
        onTriggered: {
            root.last = root.snapshot();
            root.memoryPath = root.pane.path;
        }
    }
    function snapshot() {
        return { audio: trackKey(selected(mpv.audioTracks)), sub: trackKey(selected(mpv.subtitleTracks)),
                 subDelay: mpv.subtitleDelay, volume: mpv.volume, speed: mpv.speed };
    }
    function noteChange() {
        if (memoryPath && memoryPath === pane.path && App.rememberSeries)
            save.restart();
    }
    // a wheel of volume steps is one write
    Timer {
        id: save
        interval: 800
        onTriggered: root.flush()
    }
    function flush() {
        save.stop();
        if (!memoryPath)
            return;
        const now = snapshot();
        const audio = selected(mpv.audioTracks);
        if (now.audio !== last.audio && audio)
            memory.remember(memoryPath, "audio", audio);
        if (now.sub !== last.sub)
            memory.remember(memoryPath, "sub", selected(mpv.subtitleTracks));
        for (const key of ["subDelay", "volume", "speed"])
            if (Math.abs(now[key] - last[key]) > 0.0005)
                memory.remember(memoryPath, key, now[key]);
        last = now;
    }
    Connections {
        target: root.mpv
        function onFileLoaded() { root.applyMemory(); }
        function onTracksChanged() { root.noteChange(); }
        function onSubtitleDelayChanged() { root.noteChange(); }
        function onVolumeChanged() { root.noteChange(); }
        function onSpeedChanged() { root.noteChange(); }
    }
    Connections {
        target: root.pane
        // leaving a file: its last change is written before the next one's memory is read
        function onPathChanged() {
            if (save.running)
                root.flush();
            root.memoryPath = "";
        }
    }
    function forgetAll() { return memory.forgetAll(); }

    component Key: Shortcut {
        enabled: root.pane.active && !root.dialogOpen && !root.pane.typing
        Component.onCompleted: activated.connect(root.pane.overlay.wake)
    }
    Key { sequence: "Z"; onActivated: root.adjustDelay(-0.1) }
    Key { sequence: "Shift+Z"; onActivated: root.adjustDelay(0.1) }
    Key { sequence: "G"; onActivated: root.adjustScale(0.1) }
    Key { sequence: "Shift+G"; onActivated: root.adjustScale(-0.1) }
    Key { sequence: "R"; onActivated: root.adjustOffset(1) }
    Key { sequence: "Shift+R"; onActivated: root.adjustOffset(-1) }
    Key { sequence: "Shift+Backspace"; onActivated: root.resetSubtitles() }
}
