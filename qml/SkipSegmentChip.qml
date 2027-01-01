// 跳过片头 / 跳过片尾 at the player's bottom right while playback is in an intro or outro (chapters named OP, ED,
// 片头 ..., or the show's marks, see SkipPlanner). Per kind the settings pick 自动跳过, 询问 (this chip) or 不处理.
// It shows for the segment's first 8 s and again whenever the bar does; 不跳 hides it for that segment. Skipping an
// ED that runs to the end goes to the next episode when 自动播放下一集 is on, as Jellyfin does.
//   SkipSegmentChip { pane: pane; anchors.right: parent.right; y: ... }
import QtQuick
import HxUi
import HxMiteMite.Core

MediaUpNextChip {
    id: chip
    required property var pane
    property alias planner: planner
    readonly property var segment: planner.current
    readonly property bool intro: segment.kind === "intro"
    readonly property string kindText: intro ? "片头" : "片尾"
    property real dismissedStart: -1

    function skip(s, automatic) {
        const p = chip.pane;
        if (s.kind === "outro" && s.end >= p.mpv.duration - 1 && p.nextEpisode !== null && p.autoNext)
            p.openEpisode(1);
        else
            p.mpv.seek(s.end, false, true);
        p.osd.show((automatic ? "已自动跳过" : "已跳过") + (s.kind === "intro" ? "片头" : "片尾"), "skip-forward");
    }

    // edge: introStart | introEnd | outroStart | outroEnd, or clear; the settings popup rows and the 标记 actions
    function markEdge(edge) {
        const p = chip.pane;
        if (edge === "clear") {
            planner.clearMarks();
            p.osd.show("已清除本番的片头片尾标记", "skip-forward");
            return;
        }
        planner.mark(edge);
        const kind = edge.startsWith("intro") ? "intro" : "outro";
        const s = planner.segments.find(x => x.kind === kind);
        const name = kind === "intro" ? "片头" : "片尾";
        if (s && !s.marked)
            p.osd.show("本集章节里已有" + name + ", 标记留给没有章节的集", "skip-forward");
        else if (s)
            p.osd.show(name + "  " + p.clock(s.start) + " – " + p.clock(s.end) + "  ·  本番各集照此提示", "skip-forward");
    }

    caption: kindText + "  " + pane.clock(segment.start || 0) + " – " + pane.clock(segment.end || 0)
    title: "跳过" + kindText
    cancelText: "不跳"
    shown: segment.mode === "ask" && segment.start !== dismissedStart && pane.mpv.duration > 0 && !pane.popupOpen
           && (pane.mpv.position - segment.start < 8 || pane.overlay.shown)
    onClicked: skip(segment, false)
    onCancelled: dismissedStart = segment.start

    SkipPlanner {
        id: planner
        path: chip.pane.path
        chapters: chip.pane.mpv.chapters
        duration: chip.pane.mpv.duration
        position: chip.pane.mpv.position
        onPathChanged: chip.dismissedStart = -1
        onAutoSkip: s => chip.skip(s, true)
    }
}
