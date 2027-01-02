# 更新日志 / Changelog

版本号写在 `CMakeLists.txt` 的 `project(VERSION)`; 推 `v<版本>` 标签由 `appimage.yml` 发 Release (附 AppImage, `hx-appimage-install.sh`, `update.sh`, `SHA256SUMS`), Release 正文由 `packaging/release_notes.py` 按合并的 PR 生成. main 上每次合并另发 `v<版本>-r<n>` 滚动版.

## [0.2.0] - 2027-01-02

### 界面

- 主页面放进 HxUi PageHost + Staged (第一次用时离开点击帧建好并保留, 渲染线程交叉淡入), Pages 注册表, HX-UI-Qt v0.26.0 (#94)
- 迁到 HX-UI-Qt 现代界面 (0.25.0): SettingsPage 设置, CommandPalette, 外观, 标题栏, 更新横幅 (#90)

### 功能

- 增强: 真人预设换 ArtCNN_C4F16_DS + KrigBilateral, 去掉 1.3 倍门槛 (#92)

### 修复

- 放大后拖动写 zoom / pan 不再等 mpv 播放循环 (#87)

### 性能

- 设置页第一次显示时才建, 打开视频的首帧不再等快捷键列表 (#85)
- 安装时解开 AppImage, 菜单项直跑解开的版本, 启动不再挂载 (#84)
- 打开视频快约 1.6 秒: 动作登记只通知一次, 着色器链异步设置 (#82)

## [0.1.0] - 2027-01-01

- 第一版 (以 `v0.1.0-r<n>` 滚动发布): 播放器, 增强, 章节 / 片头片尾, 书签, A-B 循环, 字幕调节, MPRIS, 动作注册表与命令面板, 应用内更新 (#43 - #80)
