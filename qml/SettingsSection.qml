// Root of one settings group. Any qml/SettingsGroup<Name>.qml whose root is a SettingsSection shows up on the
// settings page by itself (App.settingsGroupFiles lists them); nothing else to register:
//   SettingsSection {
//       title: "补帧"; iconName: "gauge"; order: 50
//       Card { title: "默认"; SettingRow { title: "番剧默认补帧"; ToggleSwitch { ... } } }
//   }
// order sorts the sidebar (通用 10, 看图 20, 播放 30, 番剧 40; leave gaps). available: false hides the group.
import QtQuick
import HxUi

Page {
    property string iconName: "settings"
    property int order: 100
    property bool available: true
    maxContentWidth: 760
}
