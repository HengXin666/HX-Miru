// The player's settings popup rows that mark where this show's intro and outro are, for files without OP / ED
// chapters: the current position becomes an edge, a missing partner edge defaults 90 s away, and the show's other
// episodes get the same offsets (intro from the start, outro from the end).
//   PlayerBar { settingsContent: SkipMarkList { planner: skipChip.planner; pane: pane } }
import QtQuick
import HxUi

MediaOptionList {
    id: root
    required property var planner
    required property var pane
    readonly property var edges: [
        { value: "introStart", text: "此处为片头开始" }, { value: "introEnd", text: "此处为片头结束" },
        { value: "outroStart", text: "此处为片尾开始" }, { value: "outroEnd", text: "此处为片尾结束" }
    ]

    title: "片头片尾 (本番各集)"
    align: Text.AlignLeft
    minWidth: 160
    model: edges.map(e => ({ text: e.text, value: e.value, checked: false }))
               .concat(planner.hasMarks ? [{ text: "清除本番标记", value: "clear", checked: false }] : [])
    onPicked: v => {
        if (v === "clear") {
            planner.clearMarks();
            pane.osd.show("已清除本番的片头片尾标记", "skip-forward");
            return;
        }
        planner.mark(v);
        const kind = v.startsWith("intro") ? "intro" : "outro";
        const s = planner.segments.find(x => x.kind === kind);
        const name = kind === "intro" ? "片头" : "片尾";
        if (s && !s.marked)
            pane.osd.show("本集章节里已有" + name + ", 标记留给没有章节的集", "skip-forward");
        else if (s)
            pane.osd.show(name + "  " + pane.clock(s.start) + " – " + pane.clock(s.end) + "  ·  本番各集照此提示", "skip-forward");
    }
}
