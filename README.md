# HX-Miru

图片查看与番剧播放, 给 KDE Plasma (Wayland) 用: 大图秒开, 按住方向键连翻不卡; libmpv 播放, ASS 字幕原样渲染, 番剧记进度

## 安装

AppImage (CI 的 appimage 产物, 或 `packaging/build-appimage.sh` 打出的 `dist/HX-Miru-*.AppImage`):

```sh
packaging/install-appimage.sh HX-Miru-0.1.0-x86_64.AppImage  # 放到 ~/Apps/HX-Miru.AppImage, 加开始菜单项和图标
```

从源码构建:

```sh
packaging/install.sh            # 构建并装到 ~/.local
packaging/install.sh --default  # 同时设为图片和视频的默认打开方式
```

依赖: Qt 6.8+, libmpv, libvips, ffmpeg (视频缩略图); 界面组件来自 HX-UI-Qt (CMake 按 tag 拉取)

## 用法

`hx-miru <文件|目录>`: 打开图片进入看图, 打开视频直接播放, 打开目录进入网格; 不带参数打开番剧列表

| 看图 | |
|---|---|
| ← → / PgUp PgDn / 空格 | 上一张 / 下一张 (目录顺序同 Dolphin) |
| Home End | 第一张 / 最后一张 |
| Enter | 切换网格 |
| Del | 移到回收站 (可撤销) |
| Ctrl+C | 复制图片 |
| R / Shift+R | 旋转 (只改显示) |
| I | 信息面板 |
| + - 0 1 | 放大 缩小 适应 100% |
| F / 双击 | 全屏 |

播放器为 B 站式: 画面铺满, 鼠标一动底部控制栏 (进度条, 播放, 下一集, 时间, 选集, 倍速, 字幕, 音量, 设置, 全屏) 和顶部标题淡入, 静止 2 秒连同光标淡出; 控制栏出现时底部字幕自动上移, ASS 样式不变. 进度条悬停显示时间和预览帧, 片尾右下角出现 "即将播放"

| 播放 | |
|---|---|
| 空格 / 单击 | 播放暂停 (画面中央闪一下图标) |
| ← → (Shift) | 后退 / 前进 5 秒 (60 秒) |
| ↑ ↓ / 滚轮 | 音量 (中央小提示 "音量 60%") |
| [ ] / Backspace | 减速 加速 / 恢复 1× |
| j / J | 下一个 / 上一个字幕 |
| a | 切换音轨 |
| s | 截图到 ~/Pictures/HX-Miru |
| n / p | 下一集 / 上一集 |
| 双击 | 全屏 |
| Esc | 关闭弹出菜单 / 退出全屏 / 返回 |

## 开发

```sh
cmake -S . -B build -G Ninja -DFETCHCONTENT_SOURCE_DIR_HXUIQT=<HX-UI-Qt 检出>
cmake --build build && ctest --test-dir build
scripts/shot-data.sh && build/src/ui/hx-miru --screenshot-dir /tmp/shots --screenshot-all
```

核心库的接口和设计见 `docs/core.md`
