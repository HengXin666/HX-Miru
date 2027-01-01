// 设置 → 音效: the audio preset per kind of video. Saved through App (XDG config); an open player follows at once
import QtQuick
import HxUi
import HxMiteMite.App
import "effects.js" as Fx

SettingsSection {
    id: group
    title: "音效"
    iconName: "audio-lines"
    order: 34
    property string kind: "anime"

    property int rev: 0
    Connections { target: App; function onEffectChanged() { ++group.rev; } }
    // rev < 0 never holds; the comparison keeps the read of rev, which AOT may drop from `(rev, ...)` (see EffectsPopup)
    readonly property string current: rev < 0 ? "" : App.effectFor(kind, "audioFx")
    readonly property string shown: current === "off" ? (rev < 0 ? "" : App.effectLastOn(kind, "audioFx")) : current

    Card {
        title: "按视频种类"
        KindPicker { kind: group.kind; onPicked: k => group.kind = k }
        SettingRow {
            divider: true
            title: "音效"
            text: "番剧: 对白更清楚, 响度缓慢拉平; 真人: 人声增强; 环绕: 多声道片源在耳机里虚拟环绕. 关掉即原声"
            SegmentedControl {
                size: "sm"
                enabled: group.current !== "off"
                model: Fx.choices.audioFx.map(c => c.text)
                currentIndex: Math.max(0, Fx.choices.audioFx.findIndex(c => c.value === group.shown))
                onActivated: i => App.setEffectFor(group.kind, "audioFx", Fx.choices.audioFx[i].value)
            }
            ToggleSwitch {
                checked: group.current !== "off"
                onToggled: App.setEffectFor(group.kind, "audioFx", checked ? App.effectLastOn(group.kind, "audioFx") : "off")
            }
        }
    }
}
