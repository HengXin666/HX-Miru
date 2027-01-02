// The player's right-click menu: rows are the registered actions (title, current key, tick), plus the live lists of
// audio and subtitle tracks and the speeds; rebuilt on every open so keys, ticks and tracks are current
import QtQuick
import HxUi
import HxMiteMite.App

Menu {
    id: menu
    required property var pane
    readonly property var mpv: pane.mpv
    readonly property var speeds: [0.5, 0.75, 1, 1.25, 1.5, 2, 3]

    // a row for a registered action; null when it is not registered
    function act(id, text) {
        const a = Actions.action(id);
        if (!a)
            return null;
        const keys = Actions.keys(id);
        return { id: "act:" + id, text: text || a.title, icon: a.iconName, shortcut: keys.length ? Actions.keyText(keys[0]) : "",
                 enabled: a.enabled, checkable: a.checkable, checked: a.checked };
    }
    function rows(list) { return list.filter(e => e !== null); }
    function trackRows(kind, tracks) {
        const out = tracks.map(t => ({ id: kind + ":" + t.id, text: t.label, checkable: true, checked: t.selected }));
        if (kind === "sub")
            out.unshift({ id: "sub:-1", text: "关闭", checkable: true, checked: !tracks.some(t => t.selected) });
        else if (!out.length)
            out.push({ text: "没有音轨", enabled: false });
        return out;
    }
    // the delay, size and position now, for the 字幕调节 row (PlayerTracks' OSD wording)
    function subtitleState() {
        const d = mpv.subtitleDelay;
        const delay = Math.abs(d) < 0.0005 ? "0 秒" : (d > 0 ? "+" : "−") + pane.tracks.seconds(Math.abs(d)) + " 秒";
        return delay + " · " + Math.round(App.subtitleScale * 100) + "%";
    }
    function build() {
        const sep = { separator: true };
        return rows([
            act("window.openFile"),
            sep,
            act("player.playPause", mpv.paused ? "播放" : "暂停"),
            { text: "音轨", icon: "audio-lines",
              children: rows(trackRows("audio", mpv.audioTracks).concat([sep, act("player.loadAudio"), act("player.nextAudio")])) },
            { text: "字幕", icon: "captions",
              children: rows(trackRows("sub", mpv.subtitleTracks).concat([sep, act("player.loadSubtitle"), act("player.nextSubtitle"), sep,
                              { text: "字幕调节  " + subtitleState(), icon: "timer",
                                children: rows([act("player.subDelayEarlier"), act("player.subDelayLater"), sep,
                                                act("player.subBigger"), act("player.subSmaller"), sep,
                                                act("player.subUp"), act("player.subDown"), sep,
                                                act("player.subReset")]) }])) },
            { text: "倍速  " + pane.bar.speedText(mpv.speed), icon: "gauge",
              children: rows(speeds.map(v => ({ id: "speed:" + v, text: v + "x", checkable: true, checked: Math.abs(mpv.speed - v) < 0.001 }))
                            .concat([sep, act("player.speedDown"), act("player.speedUp"), act("player.speedReset")])) },
            act("player.abLoop", !pane.abLoop.hasA ? "A-B 循环: 设 A 点" : pane.abLoop.looping ? "A-B 循环 (点此关闭)" : "A-B 循环: 设 B 点"),
            { text: "书签", icon: "bookmark", children: rows([act("player.bookmarkAdd"), act("player.bookmarkNote"), act("player.bookmarks")]) },
            { text: "章节与片头", icon: "list-ordered",
              children: rows([act("player.chapterPrev"), act("player.chapterNext"), sep,
                              act("player.skipSegment", pane.skipChip.segment.kind === "outro" ? "跳过片尾" : "跳过片头"), sep,
                              act("player.markIntroStart", "此处为片头开始"), act("player.markIntroEnd", "此处为片头结束"),
                              act("player.markOutroStart", "此处为片尾开始"), act("player.markOutroEnd", "此处为片尾结束"),
                              act("player.clearMarks")]) },
            { text: "画面", icon: "sparkles",
              children: rows([act("player.enhance"), act("player.interpolation"), act("player.compare"), sep,
                              act("player.refine", pane.refine.menuText), act("player.refineToggle"), sep,
                              act("player.zoomIn"), act("player.zoomOut"), act("player.zoomReset"), sep,
                              { id: "settings", text: "画质与补帧设置…", icon: "settings" }]) },
            sep,
            act("player.screenshot"),
            act("window.fullscreen"),
            act("player.info"),
            sep,
            act("window.palette"),
            act("window.keys")
        ]);
    }
    function show(x, y) {
        model = build();
        popup(x, y);
    }

    onTriggered: id => {
        const s = String(id);
        const colon = s.indexOf(":");
        const kind = s.slice(0, colon), value = s.slice(colon + 1);
        if (kind === "act")
            Actions.trigger(value);
        else if (kind === "audio" || kind === "sub") {
            mpv.selectTrack(kind, Number(value));
            const t = (kind === "sub" ? mpv.subtitleTracks : mpv.audioTracks).find(x => x.id === Number(value));
            pane.osd.show((kind === "sub" ? "字幕  " : "音轨  ") + pane.trackName(t), kind === "sub" ? "captions" : "audio-lines");
        } else if (kind === "speed")
            pane.setSpeed(Number(value));
        else if (s === "settings")
            pane.host.openSettings("画质与补帧");
    }
}
