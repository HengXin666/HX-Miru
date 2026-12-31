// Names for the player's four effects, shared by the bar's status button, its popup, the OSD and the settings
.pragma library

// in the order MpvItem.effects lists them; short: the bar, title: the popup and the settings
const order = ["interpolation", "enhance", "hwdec", "audioFx"];
const short = { interpolation: "补帧", enhance: "增强", hwdec: "硬解", audioFx: "音效" };
const title = { interpolation: "补帧", enhance: "画质增强", hwdec: "硬件解码", audioFx: "音效" };

// the "on" values of each setting, as the settings and the popup offer them
const choices = {
    interpolation: [{ text: "2x", value: "x2" }, { text: "满帧", value: "display" }],
    enhance: [{ text: "番剧", value: "anime" }, { text: "真人", value: "live" }],
    level: [{ text: "标准", value: "standard" }, { text: "高", value: "high" }],
    audioFx: [{ text: "番剧", value: "anime" }, { text: "真人", value: "live" }, { text: "环绕", value: "surround" }],
    hwdec: [{ text: "自动", value: "auto-safe" }, { text: "兼容", value: "auto-copy-safe" }]
};

function label(setting, value) {
    if (value === "off" || value === "no")
        return "关";
    const c = (choices[setting] || []).find(x => x.value === value);
    return c ? c.text : value;
}

// one line for a status entry {state, text}; a blocked one is the reason (shown in the warning colour)
function describe(s) {
    if (!s)
        return "";
    if (s.state === "on")
        return s.text || "已生效";
    if (s.state === "blocked")
        return s.text;
    return "已关闭";
}
