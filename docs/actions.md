# 动作注册表

播放画面的右键菜单, 命令面板 (`Ctrl+K` 或 `Ctrl+Shift+P`) 和 设置 → 快捷键 读的是同一份动作表. 一个功能登记一次, 三处就都有它, 快捷键也能被用户改.

## 组成

| 文件 | 作用 |
|---|---|
| `src/ui/ActionRegistry.{h,cpp}` | QML 单例 `Actions`: 登记表, 用户改绑, 冲突检查, 持久化到 `~/.config/hx-mitemite/keys.ini` |
| `qml/AppAction.qml` | 一个动作. 它本身就是 `Shortcut`, 键绑 `Actions.overrides[actionId] ?? defaultKeys` (改绑才变, 不随别的动作登记重算), 创建时自己登记 |
| `qml/PlayerActions.qml` | 播放器的动作 (含字幕延迟/字号/位置 Z G R, 字幕复位 Shift+Backspace, 加载外挂音轨). 放在 `Main.qml` 里而不是播放器里, 没放过视频时设置页也能列出它们 |
| `qml/PlayerMenu.qml` | 画面右键菜单 (也可按 `Menu` 或 `Shift+F10` 打开); 字幕 → 字幕调节 子菜单列出延迟/字号/位置/复位 |
| `qml/CommandPalette.qml` | 命令面板: 只列当前页面能用 (`enabled`) 的动作 |
| `qml/SettingsGroupKeys.qml` | 设置 → 快捷键: 改绑, 冲突提示, 恢复默认 |

看图, 文件夹, 最近播放和窗口级的动作就地写在 `ViewerPane.qml`, `GridPane.qml`, `RecentPane.qml`, `Main.qml` 里.

## 登记一个动作

写一个 `AppAction`, 别再写裸 `Shortcut`:

```qml
AppAction {
    actionId: "player.abLoop"      // 唯一, <页面>.<动作>; 改名会丢掉用户对它的改绑
    title: "AB 循环"               // 菜单, 面板, 设置里显示的名字
    group: "播放"                  // 分组, 见下
    iconName: "repeat"             // HX-UI-Qt 的 Lucide 图标名, 可空
    defaultKeys: ["L"]             // 默认快捷键, PortableText 写法; 可空 (只在菜单和面板里)
    scopes: ["player"]             // 键在哪些页面生效, 用来查冲突
    enabled: root.ready            // 现在能不能用; 面板只列能用的, 菜单里不能用的置灰
    checkable: true                // 可选: 开关类动作, 菜单和面板显示勾
    checked: pane.abLooping
    onActivated: pane.toggleAbLoop()
}
```

播放器的动作加进 `PlayerActions.qml`, 用文件里的 `Key` / `SoundKey` / `PictureKey` (已带 `scopes: ["player"]`, 播放器在前台才启用, 按键时唤出底栏):

```qml
Key { actionId: "player.abLoop"; title: "AB 循环"; defaultKeys: ["L"]; onActivated: root.pane.toggleAbLoop() }
```

要进右键菜单, 在 `PlayerMenu.qml` 的 `build()` 里对应位置加一行 `act("player.abLoop")`. 命令面板和快捷键设置不用改, 登记了就有.

按下和松开要分开处理的键 (按住 X 看原画, 长按倍速) 不是动作, 仍用 `Keys.onPressed` / `Keys.onReleased`; 可以另登记一个没有默认键的动作放进菜单.

## 约定

- `scopes`: `player` `viewer` `grid` `recent` `anime` `settings`, 或 `global` (所有页面). 两个动作作用域有交集又用同一个键就算冲突: 设置页会指出是哪个动作并可改给新动作; 两个默认键冲突时启动日志打 `Actions: a and b both default to K`
- `group` 的顺序在 `ActionRegistry.cpp` 的 `kGroupOrder`: 播放, 画面, 音轨与字幕, 看图, 文件夹, 最近播放, 窗口, 通用. 新分组排在后面, 需要时加进去
- `defaultKeys` 用字符串, 不用 `StandardKey` (设置页要能显示和比较); 符号键直接写符号 (`"+"`, `"["`), 不写 Shift
- 菜单, 面板调用 `Actions.trigger(id)`, 它只在 `enabled` 时执行, 效果等同按键

## 持久化

只存用户改过的动作: `~/.config/hx-mitemite/keys.ini` 的 `[keys]` 组, 每个动作一行 JSON 数组, 空数组表示用户故意解绑. 改回默认就删掉那一行. 截图模式 (`--screenshot-all`) 用临时文件, `--self-test` 不存盘, 都不碰用户的.

## 测试

`ctest` 里的 `app_self_test` 跑 `hx-mitemite --self-test`: 用 qmlcachegen 编译后的 QML, 先建设置 → 快捷键页和 `PlayerActions`, 断言 `player.playPause` 绑到 Space, 改绑后 `Shortcut` 跟上, 设置页列出全部动作. 绑定一律读 `Actions.overrides` / `Actions.keymap` / `Actions.entries` 这类带 NOTIFY 的属性 (登记引起的 `changed` 攒到下一轮事件循环只发一次, 改绑立即发); 别写 `{ Actions.revision; return Actions.keys(id) }`, AOT 会把没用到值的那句读取优化掉, 绑定就不再更新. 同理 `EffectsPopup.value()` 这类靠计数器 `rev` 刷新的函数要真的用到它的值 (`rev < 0 ? "" : ...`), `app_self_test` 的 effects 项检查 rev 变了绑定会重跑.

## 以后

`Actions` + `AppAction` + 命令面板 + 改绑控件与 MiteMite 无关, 稳定后抽进 HX-UI-Qt 的业务特化组件 (#57 记着).
