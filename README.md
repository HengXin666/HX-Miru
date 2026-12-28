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

播放器为 B 站式: 画面铺满, 鼠标一动底部控制栏 (进度条, 播放, 下一集, 时间, 画质, 音效, 选集, 倍速, 字幕, 音量, 设置, 全屏) 和顶部标题淡入, 静止 2 秒连同光标淡出; 控制栏出现时底部字幕自动上移, ASS 样式不变. 进度条悬停显示时间和预览帧, 片尾右下角出现 "即将播放"

画质增强 (控制栏「画质」): 番剧增强 (Anime4K, 1080p 及以上片源用模式 A, 更低用模式 B), 真人增强 (FSRCNNX 放大亮度 + 去色带), 原画; 只在画面放大 1.2 倍以上时启用着色器, 4K 屏上 1080p 片源每帧约多 3.5 ms GPU. 番剧目录 (番剧根目录下, 或文件夹名含 番剧 / 001-番 / アニメ / anime 等) 默认番剧增强, 其他视频默认真人增强, 选择按这两类分别记住. 着色器随包装在 `share/hx-miru/shaders` (许可证见 `third_party/shaders`)

强度 (番剧增强时出现): 标准, 高 (Anime4K VL, GPU 约为标准的 3 倍). 补帧 (AppImage 才有): 关, 2x, 满帧 (按屏幕刷新率取最大整数倍, 最多 8 倍); 用 RIFE (番剧 rife-v4.6, 其他 rife-v4.25-lite, ncnn Vulkan) 经 mpv 的 vapoursynth 滤镜实时插帧, 镜头切换处不插. 档位按 `bench/rife_bench.py` 在 RTX 4080 Laptop 上的实测 (`docs/rife-bench.md`) 先筛掉跟不上的倍数: 23.976 fps 的番剧 1080p 只开 2x, 720p 最多 3x, 1440p 与 4K 不开 (显示「此分辨率显卡跟不上」); 其他视频的 rife-v4.25-lite 在 1080p 跟不上 2x, 改用 rife-v4.6. 掉帧超过一成或音画差 0.2 秒以上连续 4 秒, 自动降一档 (满帧 → 减半 → 2x → 关), 重新选择或换分辨率后再试. 这套依赖 (带 VapourSynth 的 libmpv v0.41.0, VapourSynth R73, RIFE 插件与模型, Python 标准库) 由 `packaging/build-deps.sh` 从钉死的提交构建并随 AppImage 打包, 许可证在 `share/hx-miru/licenses`. 强度和补帧同样按番剧 / 其他视频分别记住

音效 (控制栏「音效」): 番剧音效 (对白提亮, 响度缓慢拉平, 保留音乐动态), 真人音效 (人声增强, 响度拉平), 环绕 (5.1 / 7.1 经随包 HRIR 渲成耳机虚拟环绕), 原声; 切换不重开播放, 每档以限幅收尾 (true peak <= -1 dBTP), 按番剧 / 其他分别记住. 滤镜链与实测见 `docs/audio-presets.md`, HRIR 许可证见 `third_party/sofa`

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
