// 「音效」 popup on the player bar: the four audio presets; a pick applies at once, is remembered for the video's
// kind (anime vs other) and shows on the OSD
import QtQuick
import HxUi
import HxMiteMite.App

MediaPopup {
    id: popup
    required property var mpv
    required property string kind
    required property var osd
    readonly property var names: ({ anime: "番剧音效", live: "真人音效", surround: "环绕", off: "原声" })
    readonly property string label: mpv.audioFx === "off" ? "音效" : names[mpv.audioFx]
    function pick(preset) {
        App.setAudioFxFor(kind, preset);
        mpv.audioFx = preset;
        osd.show("音效  " + names[preset], "audio-lines");
    }

    MediaOptionList {
        title: popup.mpv.audioFxInfo || "音效"
        align: Text.AlignLeft
        minWidth: 160
        model: ["anime", "live", "surround", "off"].map(p => ({ text: popup.names[p], value: p }))
        current: popup.mpv.audioFx
        onPicked: v => { popup.pick(v); popup.close(); }
    }
}
