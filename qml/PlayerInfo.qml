// 属性信息 of the playing video: the file, its streams as mpv decodes them, and which effects really run
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App
import "effects.js" as Fx

Dialog {
    id: dlg
    required property var pane
    readonly property var mpv: pane.mpv
    readonly property var rows: {
        if (!opened)
            return [];
        const out = [];
        const add = (k, v, mono) => { if (v !== undefined && v !== null && String(v).length) out.push({ key: k, value: String(v), mono: !!mono }); };
        const f = App.fileInfo(pane.path);
        const sel = list => list.find(t => t.selected);
        const v = sel(mpv.videoTracks), a = sel(mpv.audioTracks), s = sel(mpv.subtitleTracks);
        add("文件", pane.fileName);
        add("位置", App.dirOf(pane.path), true);
        add("大小", f.sizeText);
        add("时长", pane.clock(mpv.duration));
        add("分辨率", mpv.videoSize.width > 0 ? mpv.videoSize.width + " × " + mpv.videoSize.height : "");
        add("视频编码", v ? v.codec : "");
        add("音轨", a ? a.label + (a.codec ? "  ·  " + a.codec : "") : "无");
        add("字幕", s ? s.label + (s.codec ? "  ·  " + s.codec : "") : "关闭");
        add("倍速", pane.bar.speedText(mpv.speed));
        Fx.order.forEach(key => add(Fx.title[key], Fx.describe(mpv.effects.find(e => e.key === key))));
        return out;
    }

    title: "属性信息"
    iconName: "info"
    dialogWidth: 520

    Repeater {
        model: dlg.rows
        KeyValueRow {
            required property var modelData
            key: modelData.key
            value: modelData.value
            mono: modelData.mono
            copyable: modelData.key === "位置" || modelData.key === "文件"
            keyMaxWidth: 96
        }
    }
    buttons: [
        Button { text: "关闭"; onClicked: dlg.close() }
    ]
}
