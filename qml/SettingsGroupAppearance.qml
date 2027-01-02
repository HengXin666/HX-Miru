// 设置 → 外观: HX-UI-Qt's ThemeEditor (preset: HX, Frosted, Liquid Glass, Vetta ...; material solid / frosted /
// liquid; accent, contrast, radius, density, motion; share strings). The theme engine keeps it (Main sets
// Theme.engine.persistent); 亮色 / 暗色 stays App.theme (通用 → 主题, the title bar's sun / moon)
import QtQuick
import QtQuick.Layouts
import HxUi
import HxMiteMite.App

SettingsSection {
    title: "外观"
    description: "主题, 侧栏材质 (磨砂 / 液态玻璃), 强调色和密度; 亮暗两套各自保存"
    iconName: "palette"
    order: 15

    SettingsGroup {
        title: "主题"
        visible: true // no SettingRows to filter: always shown with its section
        ThemeEditor {
            Layout.fillWidth: true
            Layout.margins: Theme.space3
            showModeSwitch: false
        }
    }
}
