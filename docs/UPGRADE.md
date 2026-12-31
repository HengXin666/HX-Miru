# 升级

按 HX-Home `wiki/shared/upgrade-contract.md`; 换二进制和状态文件都用 HX-UI-Qt (`cmake/HxUiQt.cmake` 钉的 tag) 的 HxUpdateCore

## 产物

- `HX-MiteMite-<版本>-x86_64.AppImage`, 由 `.github/workflows/appimage.yml` 构建: 每次合入 main 发 Release `v<版本>-r<main 提交数>` (latest), `v<版本>` tag 发正式版
- 同一个 Release 里有 `hx-appimage-install.sh` (HX-UI-Qt 的共享安装脚本, 从 AppImage 的 `usr/share/hx/` 取出), `update.sh` 和列出三者的 `SHA256SUMS`
- 本机不编译: `packaging/install-appimage.sh` 和 `packaging/update.sh` 只下载, 校验, 切换

## 安装位置

- `~/Apps/HX-MiteMite-<版本>-x86_64.AppImage`: 当前版本; `~/Apps/HX-MiteMite.AppImage` 是指向它的软链, 用一次 rename 切换
- 换下来的版本进 `~/Apps/.old/`, 只剪本应用的, 留最新 3 份; 别的应用放在 `.old/` 的文件不动
- `~/.local/share/applications/hx-mitemite.desktop` 的 `Exec=` 指向软链; 旧名 `~/Apps/HX-Miru.AppImage` 变成指向软链的软链
- 换版记录 `~/Apps/.old/HX-MiteMite.swap.json` (HX-UI-Qt `swap_guard.h` 的格式, `"schema": 1`)
- 新版先在临时目录校验 SHA256 并跑 `--self-test` (QML, libvips, libmpv), 不过就什么都不改

## 状态与版本

| 文件 | 版本号 | 读不了 | 版本比本程序新 | 快照 |
|---|---|---|---|---|
| `$XDG_STATE_HOME/hx-mitemite/progress.json` (观看进度, `ProgressStore`) | 顶层 `"version": 1` | 改名为 `progress.json.corrupt-<时间>`, 从空表重新开始 | 只读: 显示进度, 不写 | 第一次覆盖旧版本文件前留 `progress.json.pre-v1` |
| `<目录>/.hx-mitemite-undo.json` (分类整理的撤销日志, `Classifier`) | 顶层 `"version": 1` | 改名为 `.corrupt-<时间>`, 撤销报错, 文件不再挪动 | 不撤销, 不删, 下一次整理也不覆盖它 | 同上 `.pre-v1` |

- 两个文件都经 `hxui::update::StateFile` 原子写; 同一版本里不认识的顶层键原样写回, `progress.json` 每个条目里不认识的键也写回, 所以降级再升级不丢新版加的字段
- 只读时只在日志里提示 (`[progress] ... read-only`), 界面还没有横幅
- 设置 (`QSettings`) 和缩略图缓存不在此列: 缩略图是可再生的缓存

## 回滚

- 手动: `packaging/update.sh rollback` (或 Release 里的 `update.sh rollback`): 把 `.old/` 里的上一版放回, 软链和菜单项指回去, 这个版本记为被拒, 以后 `update.sh` 不再装它 (`--force` 例外); `update.sh status` 看当前状态
- 自动: 新版每次正常启动 (`main` 里 `guardStartup`) 都记一次, 窗口建好后 `confirmSwap` 确认; 两次启动都没确认, 第三次启动就自动回滚并改起上一版
- 状态文件不用回滚: 旧版本程序读到新版本文件只读不写

## 会话

- 换版不打断正在运行的 HX-MiteMite: 它一直用打开的旧文件, 下次启动才是新版; 没有常驻服务, 不重启任何东西
- 播放进度每次更新都立即写盘, 退出或换版不丢
