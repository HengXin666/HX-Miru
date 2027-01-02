// The player's actions (keys, context menu, command palette); they exist before the first video so 设置 → 快捷键
// lists them, and run only while the player shows. Every key also wakes the bar so its effect is seen
import QtQuick
import HxUi
import HxMiteMite.App

Item {
    id: root
    property var pane: null
    readonly property bool ready: pane !== null && pane.active && !pane.dialogOpen
    readonly property var mpv: pane ? pane.mpv : null
    readonly property var segment: pane ? pane.skipChip.segment : ({})

    // reads the popup's value(), so a binding on it follows saved changes and the video's kind
    function effectOn(key) {
        if (!pane)
            return false;
        const v = pane.effectsPopup.value(key);
        return v !== "off" && v !== "no";
    }
    function toggleEffect(key) { pane.effectsPopup.switchEffect(key, !effectOn(key)); }

    component Key: AppAction {
        group: "播放"
        scopes: ["player"]
        enabled: root.ready
        Component.onCompleted: activated.connect(() => { if (root.pane) root.pane.overlay.wake(); })
    }
    Key { actionId: "player.playPause"; title: "播放 / 暂停"; iconName: "play"; defaultKeys: ["Space"]; onActivated: root.pane.togglePlay() }
    Key { actionId: "player.seekBack"; title: "后退 5 秒"; defaultKeys: ["Left"]; onActivated: root.pane.seekBy(-5) }
    // held: 长按临时倍速 (SpeedHold, released in PlayerPane's Keys.onReleased); without the keys there its release
    // would never come, so it stays a plain seek. Repeats land here too and SpeedHold.press() ignores them
    Key {
        actionId: "player.seekForward"; title: "前进 5 秒 (按住临时倍速)"; defaultKeys: ["Right"]
        onActivated: root.pane.keysHere ? root.pane.speedHold.press(root.mpv.speed) : root.pane.seekBy(5)
    }
    Key { actionId: "player.seekBackLong"; title: "后退 1 分钟"; defaultKeys: ["Shift+Left"]; onActivated: root.pane.seekBy(-60) }
    Key { actionId: "player.seekForwardLong"; title: "前进 1 分钟"; defaultKeys: ["Shift+Right"]; onActivated: root.pane.seekBy(60) }
    Key { actionId: "player.frameNext"; title: "下一帧"; defaultKeys: ["."]; onActivated: root.mpv.stepFrame(false) }
    Key { actionId: "player.framePrev"; title: "上一帧"; defaultKeys: [","]; onActivated: root.mpv.stepFrame(true) }
    Key { actionId: "player.prevEpisode"; title: "上一集"; iconName: "skip-back"; defaultKeys: ["P"]; onActivated: root.pane.openEpisode(-1) }
    Key { actionId: "player.nextEpisode"; title: "下一集"; iconName: "skip-forward"; defaultKeys: ["N"]; onActivated: root.pane.openEpisode(1) }
    Key { actionId: "player.speedDown"; title: "减速 0.1x"; defaultKeys: ["["]; onActivated: root.pane.setSpeed(root.mpv.speed - 0.1) }
    Key { actionId: "player.speedUp"; title: "加速 0.1x"; defaultKeys: ["]"]; onActivated: root.pane.setSpeed(root.mpv.speed + 0.1) }
    Key { actionId: "player.speedReset"; title: "恢复原速"; defaultKeys: ["Backspace"]; onActivated: root.pane.setSpeed(1) }
    // A-B 循环: each press sets A, then B, then clears (AbLoop)
    Key {
        actionId: "player.abLoop"; title: "A-B 循环 (设 A / 设 B / 关闭)"; iconName: "repeat"; defaultKeys: ["L"]
        checkable: true; checked: root.pane !== null && root.pane.abLoop.looping
        onActivated: root.pane.cycleLoop()
    }
    Key {
        actionId: "player.abLoopClear"; title: "清除 A-B 循环"; defaultKeys: ["Shift+L"]
        enabled: root.ready && root.pane.abLoop.hasA
        onActivated: root.pane.clearLoop()
    }
    // 书签, kept per file (Bookmarks); they show as dots on the seek bar
    Key { actionId: "player.bookmarkAdd"; title: "加书签"; iconName: "bookmark"; defaultKeys: ["B"]; onActivated: root.pane.addBookmark(false) }
    Key { actionId: "player.bookmarkNote"; title: "加书签并写备注"; defaultKeys: ["Ctrl+B"]; onActivated: root.pane.addBookmark(true) }
    Key { actionId: "player.bookmarks"; title: "书签列表"; iconName: "list"; defaultKeys: ["Shift+B"]; onActivated: root.pane.bookmarkPopup.toggle() }
    Key { actionId: "player.chapterPrev"; title: "上一章"; iconName: "skip-back"; defaultKeys: ["PgUp"]; onActivated: root.pane.jumpChapter(-1) }
    Key { actionId: "player.chapterNext"; title: "下一章"; iconName: "skip-forward"; defaultKeys: ["PgDown"]; onActivated: root.pane.jumpChapter(1) }
    // the intro or outro playing now (SkipSegmentChip), whatever 设置 → 片头片尾 says for this kind
    Key {
        actionId: "player.skipSegment"; title: "跳过片头 / 片尾"; iconName: "skip-forward"; defaultKeys: ["Ctrl+Right"]
        enabled: root.ready && root.segment.kind !== undefined
        onActivated: root.pane.skipChip.skip(root.segment, false)
    }
    component MarkKey: Key {
        required property string edge
        onActivated: root.pane.skipChip.markEdge(edge)
    }
    MarkKey { actionId: "player.markIntroStart"; title: "标记片头开始 (本番各集)"; edge: "introStart" }
    MarkKey { actionId: "player.markIntroEnd"; title: "标记片头结束 (本番各集)"; edge: "introEnd" }
    MarkKey { actionId: "player.markOutroStart"; title: "标记片尾开始 (本番各集)"; edge: "outroStart" }
    MarkKey { actionId: "player.markOutroEnd"; title: "标记片尾结束 (本番各集)"; edge: "outroEnd" }
    MarkKey {
        actionId: "player.clearMarks"; title: "清除本番片头片尾标记"; edge: "clear"
        enabled: root.ready && root.pane.skipChip.planner.hasMarks
    }
    Key { actionId: "player.screenshot"; title: "截图"; iconName: "image"; defaultKeys: ["S"]; onActivated: root.pane.screenshot() }
    Key { actionId: "player.info"; title: "属性信息"; iconName: "info"; defaultKeys: ["I"]; onActivated: root.pane.showInfo() }
    Key { actionId: "player.menu"; title: "右键菜单"; iconName: "ellipsis"; defaultKeys: ["Menu", "Shift+F10"]; onActivated: root.pane.showMenu() }
    // closes a popup first, then leaves fullscreen, then goes back
    Key {
        actionId: "player.back"; title: "返回 / 关闭弹层 / 退出全屏"; iconName: "arrow-left"; defaultKeys: ["Esc"]
        onActivated: {
            if (root.pane.popupOpen) root.pane.closePopups();
            else if (root.pane.host.fullscreen) root.pane.fullscreenRequested();
            else root.pane.leave();
        }
    }

    component SoundKey: Key { group: "音轨与字幕" }
    SoundKey { actionId: "player.volumeUp"; title: "音量 +5 (长按倍速时升档)"; iconName: "volume-2"; defaultKeys: ["Up"]; onActivated: if (!root.pane.speedHold.step(1)) root.pane.setVolume(root.mpv.volume + 5) }
    SoundKey { actionId: "player.volumeDown"; title: "音量 -5 (长按倍速时降档)"; iconName: "volume-1"; defaultKeys: ["Down"]; onActivated: if (!root.pane.speedHold.step(-1)) root.pane.setVolume(root.mpv.volume - 5) }
    SoundKey {
        actionId: "player.mute"; title: "静音"; iconName: "volume-x"; defaultKeys: ["M"]
        checkable: true; checked: root.mpv !== null && root.mpv.muted
        onActivated: root.pane.bar.muteRequested(!root.mpv.muted)
    }
    SoundKey { actionId: "player.nextSubtitle"; title: "下一个字幕"; iconName: "captions"; defaultKeys: ["J"]; onActivated: root.pane.cycleTrack("sub", 1) }
    SoundKey { actionId: "player.prevSubtitle"; title: "上一个字幕"; defaultKeys: ["Shift+J"]; onActivated: root.pane.cycleTrack("sub", -1) }
    SoundKey { actionId: "player.loadSubtitle"; title: "加载字幕…"; iconName: "file-text"; onActivated: root.pane.loadSubtitle() }
    SoundKey { actionId: "player.nextAudio"; title: "下一个音轨"; iconName: "audio-lines"; defaultKeys: ["A"]; onActivated: root.pane.cycleTrack("audio", 1) }
    SoundKey { actionId: "player.loadAudio"; title: "加载外挂音轨…"; iconName: "audio-lines"; onActivated: root.pane.tracks.openAudioDialog() }
    // 字幕调节 (PlayerTracks): delay in 100 ms steps, size, position; the settings popup's 字幕 rows step finer
    SoundKey { actionId: "player.subDelayEarlier"; title: "字幕提前 0.1 秒"; iconName: "timer"; defaultKeys: ["Z"]; onActivated: root.pane.tracks.adjustDelay(-0.1) }
    SoundKey { actionId: "player.subDelayLater"; title: "字幕延后 0.1 秒"; iconName: "timer"; defaultKeys: ["Shift+Z"]; onActivated: root.pane.tracks.adjustDelay(0.1) }
    SoundKey { actionId: "player.subBigger"; title: "字幕放大"; iconName: "zoom-in"; defaultKeys: ["G"]; onActivated: root.pane.tracks.adjustScale(0.1) }
    SoundKey { actionId: "player.subSmaller"; title: "字幕缩小"; iconName: "zoom-out"; defaultKeys: ["Shift+G"]; onActivated: root.pane.tracks.adjustScale(-0.1) }
    SoundKey { actionId: "player.subUp"; title: "字幕上移"; iconName: "arrow-up"; defaultKeys: ["R"]; onActivated: root.pane.tracks.adjustOffset(1) }
    SoundKey { actionId: "player.subDown"; title: "字幕下移"; iconName: "arrow-down"; defaultKeys: ["Shift+R"]; onActivated: root.pane.tracks.adjustOffset(-1) }
    SoundKey { actionId: "player.subReset"; title: "字幕复位 (延迟 / 字号 / 位置)"; iconName: "rotate-ccw"; defaultKeys: ["Shift+Backspace"]; onActivated: root.pane.tracks.resetSubtitles() }

    component PictureKey: Key { group: "画面" }
    PictureKey {
        actionId: "player.zoomIn"; title: "放大画面"; iconName: "zoom-in"; defaultKeys: ["Ctrl+=", "Ctrl++"]
        onActivated: root.pane.zoomBy(0.3219, root.pane.width / 2, root.pane.height / 2)
    }
    PictureKey {
        actionId: "player.zoomOut"; title: "缩小画面"; iconName: "zoom-out"; defaultKeys: ["Ctrl+-"]
        onActivated: root.pane.zoomBy(-0.3219, root.pane.width / 2, root.pane.height / 2)
    }
    PictureKey { actionId: "player.zoomReset"; title: "画面复原"; iconName: "maximize"; defaultKeys: ["Ctrl+0"]; onActivated: root.pane.resetView() }
    PictureKey {
        actionId: "player.compare"; title: "对比原画"; iconName: "eye"; defaultKeys: ["C"]
        checkable: true; checked: root.mpv !== null && root.mpv.compare
        onActivated: root.pane.toggleCompare()
    }
    PictureKey {
        actionId: "player.enhance"; title: "画质增强"; iconName: "sparkles"
        checkable: true; checked: root.effectOn("enhance")
        onActivated: root.toggleEffect("enhance")
    }
    // 离线精修 (hx-refine, tools/hx-refine): queue this file; play the refined track or the original
    PictureKey {
        actionId: "player.refine"; title: "离线精修此视频"; iconName: "sparkles"
        enabled: root.ready && root.pane.refine.canEnqueue
        onActivated: root.pane.refine.enqueue()
    }
    PictureKey {
        actionId: "player.refineToggle"; title: "播放离线精修版"
        enabled: root.ready && root.pane.refine.job.finalPath !== ""
        checkable: true; checked: root.pane !== null && root.pane.refinedOn
        onActivated: root.pane.refine.toggle()
    }
    PictureKey {
        actionId: "player.interpolation"; title: "补帧"; iconName: "gauge"
        enabled: root.ready && App.interpolationBuilt
        checkable: true; checked: root.effectOn("interpolation")
        onActivated: root.toggleEffect("interpolation")
    }
}
