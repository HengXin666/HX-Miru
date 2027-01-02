// Root of one settings group: HX-UI-Qt's SettingsSection (a page of the SettingsPage in SettingsPane) plus the two
// things the pane needs to find and sort it. Any qml/SettingsGroup<Name>.qml whose root is a SettingsSection shows up
// on the settings page by itself (App.settingsGroupFiles lists them); nothing else to register:
//   SettingsSection {
//       title: "补帧"; iconName: "gauge"; order: 50; description: "一句话说明"
//       SettingsGroup { title: "默认"; SettingRow { title: "番剧默认补帧"; ToggleSwitch { ... } } }
//   }
// order sorts the section list (通用 10, 看图 20, 播放 30, 番剧 40; leave gaps). available: false hides the section.
// Rows go in SettingsGroups (Codex inset lists; the group draws the hairlines, so no `divider` on the rows) and take
// part in the page's search by their title / text / keywords.
import QtQuick
import HxUi as Hx

Hx.SettingsSection {
    property int order: 100
    property bool available: true
}
