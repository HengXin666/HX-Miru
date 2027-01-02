# 升级

按 HX-Home `wiki/shared/upgrade-contract.md`; 换二进制和状态文件都用 HX-UI-Qt (`cmake/HxUiQt.cmake` 钉的 tag) 的 HxUpdateCore

## 产物

- `HX-MiteMite-<版本>-x86_64.AppImage`, 由 `.github/workflows/appimage.yml` 构建: 每次合入 main 发 Release `v<版本>-r<main 提交数>` (latest), `v<版本>` tag 发正式版
- 同一个 Release 里有 `hx-appimage-install.sh` (HX-UI-Qt 的共享安装脚本, 从 AppImage 的 `usr/share/hx/` 取出), `update.sh` 和列出三者的 `SHA256SUMS`
- 本机不编译: `packaging/install-appimage.sh` 和 `packaging/update.sh` 只下载, 校验, 切换

## 安装位置

- `~/Apps/HX-MiteMite-<版本>-x86_64.AppImage`: 当前版本; `~/Apps/HX-MiteMite.AppImage` 是指向它的软链, 用一次 rename 切换
- 换下来的版本进 `~/Apps/.old/`, 只剪本应用的, 留最新 3 份; 别的应用放在 `.old/` 的文件不动
- 新版同时解开到 `~/Apps/.HX-MiteMite/<版本>/` (安装脚本的 `--extract`), 启动不再挂载 squashfs: 本机无窗口测, 启动到窗口第一帧 AppImage 中位 743-972 ms, 解开直跑 465 ms (#83)
- `~/.local/share/applications/hx-mitemite.desktop` 的 `Exec=` 指向 `~/Apps/.HX-MiteMite/run`: 它跟着软链找版本, 设好 `APPIMAGE` 等变量 (swap guard 和应用内更新照旧认 AppImage) 再跑解开的 `AppRun`; 那个版本没解开 (应用内更新后) 就跑 AppImage 本身并在后台解开. `~/Apps/HX-MiteMite.AppImage` 还是 AppImage, 直接跑也行; 旧名 `~/Apps/HX-Miru.AppImage` 变成指向软链的软链
- 解开的版本只留在用的和换版记录里的上一版 (回退后仍是解开直跑), 有进程从里面跑着的不删; 每份约 440 MB
- 换版记录 `~/Apps/.old/HX-MiteMite.swap.json` (HX-UI-Qt `swap_guard.h` 的格式, `"schema": 1`)
- 新版先在临时目录校验 SHA256 并跑 `--self-test` (QML, libvips, libmpv), 不过就什么都不改

## 应用内更新

- 设置 → 更新: 当前版本 (`0.1.0-r<N>`, 提交, 构建日期; `cmake/BuildInfo.cmake`, CI 传入), 检查更新, 启动后自动检查 (每次启动 / 每天 / 每周), 自动下载; 偏好在 `~/.config/hx-mitemite/update.ini`
- 检查读 `releases.atom` (不占 GitHub API 次数), `r9 < r10` 按数字比 (HX-UI-Qt `HxUpdater.revisionTag`), 分支上的 `-r<N>-g<提交>` 预发布不提供
- 下载 AppImage 与 `SHA256SUMS` 到 `~/Apps` 里的隐藏 `.part`, 校验不符就删掉, 旧文件不动; 校验通过后原子换上, 软链 `HX-MiteMite.AppImage` 指过去, 旧版进 `.old/` (本应用留 3 份), 写换版记录, 和 `update.sh` 同一套确认与自动回滚
- 新版在窗口顶部提示, 下载完成提示重启; 不强制重启, 关掉提示也只是这一版不再弹
- 不是安装的 AppImage (源码构建) 只看更新日志, 不替换任何文件; 视频, 进度和设置从不动
- 更新日志 / 版本对比读 Release 正文 (`/releases`, 每页 100, 最多 3 页), 缓存在 `~/.cache/hx-mitemite/releases-<owner>-<repo>.json`, 离线或被限流时显示缓存
- Release 正文由 `packaging/release_notes.py` 生成: 上一个 `v*` tag 以来 main 上合入的 PR 标题按 新功能 / 修复 / 性能 / 其他 分组, 每条带 PR 链接, 开头一行是提交与日期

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
