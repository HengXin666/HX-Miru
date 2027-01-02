// One user action, registered with Actions: its keys come from there (the user's rebinding or defaultKeys), and the
// context menu, the command palette and 设置 → 快捷键 list it. enabled says whether it can run here and now.
// How to add one: docs/actions.md
import QtQuick
import HxMiteMite.App

Shortcut {
    id: action
    required property string actionId
    required property string title
    property string group: "通用"
    property string iconName: ""
    property list<string> defaultKeys
    // where the keys apply, for the conflict check: player | viewer | grid | recent | anime | settings | global
    property list<string> scopes: ["global"]
    property bool checkable: false
    property bool checked: false

    // runs it as its key would; the menu and the palette call this
    function trigger() {
        if (enabled)
            activated();
    }

    context: Qt.WindowShortcut
    // the user's rebinding, else the defaults: not keymap, which fills in only once the action has registered
    sequences: Actions.overrides[actionId] ?? defaultKeys
    Component.onCompleted: Actions.add(action)
}
