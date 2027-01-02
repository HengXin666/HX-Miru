# mitemitecore

`src/core` 的静态库 `mitemitecore` (别名 `MiteMite::Core`): 目录模型, 图片管线, 缩略图, libmpv 播放项, 分类整理, 番剧进度. 界面只通过下面的 QML 类型和 `image://mitemite/` 用它

## 接入 (main.cpp)

```cpp
#include "MiteMiteTypes.h"
#include "MpvItem.h"
#include <clocale>

QGuiApplication app(argc, argv);
std::setlocale(LC_NUMERIC, "C");   // libmpv 要求, 放在 QGuiApplication 之后
mitemite::MpvItem::requireOpenGL();     // 在第一个 QQuickWindow 之前; MpvItem 只在 OpenGL 场景图上画
mitemite::registerQmlTypes();           // import HxMiteMite.Core 1.0
QQmlApplicationEngine engine;
mitemite::installImageProvider(&engine);
```

CMake: `target_link_libraries(hx-mitemite PRIVATE MiteMite::Core)`. 依赖 Qt 6.8 起的 Core Gui Concurrent Qml Quick OpenGL, pkg-config 的 `mpv` 和 `vips`

## QML 类型 (HxMiteMite.Core 1.0)

| 类型 | 用途 | 主要成员 |
|---|---|---|
| `DirModel` | 一个目录的媒体文件, 顺序同 Dolphin | `folder`, `filter` (`DirModel.All/Images/Videos`), `showDirs`, `loading`, `count`; 角色 `path name size mtime isVideo isImage isDir`; `openFile(path)`, `indexOfPath(path)`, `pathAt(row)`, `isVideoAt(row)`, `stepFrom(row, step, imagesOnly)`, `get(row)`, `refresh()`; 信号 `loaded()` |
| `MpvItem` | 视频播放 | `path`, `paused`, `position` (写入即 keyframe seek), `duration`, `volume`, `muted`, `speed`, `hwdec`, `hwdecCurrent`, `mediaTitle`, `eofReached`, `audioTracks`, `subtitleTracks`, `videoTracks`, `chapters`, `bufferedRanges`, `videoSize` (video-out-params 的 dw × dh, 宽高一次到位, 含旋转), `subtitleLiftSupported`, `enhance` (`off` / `anime` / `live`, 画质增强预设, 按片源与所在屏幕尺寸选着色器), `enhanceInfo` (当前在做什么, 给菜单), `audioFx` (`off` / `anime` / `live` / `surround`, 音效预设), `audioFxInfo` (对当前音轨做什么, 给菜单); `play() pause() togglePause() seek(s, relative, exact) stepFrame(back) selectTrack(type, id) addSubtitle(file) setOption(name, value) command(args) stop() screenshot() setSubtitleLift(fraction)`; 信号 `fileLoaded() endFile(reason) errorOccurred(msg)` |
| `Classifier` | 图片和视频分到子目录 | `imageFolder` (默认 `图片`), `videoFolder` (默认 `视频`); `planFor(dir)` 返回 `[{from, to, name, kind}]` 供预览, `applyPlan(dir)`, `undoLast(dir)`, `canUndo(dir)`; 信号 `applied undone failed` |
| `AnimeLibrary` | 一个番剧目录 | `folder`, `episodes` (`[{path, name, episode, season, special, position, duration, finished}]` 已按集排好), `continuePath`; `saveProgress(path, pos, dur)` (播放中每几秒调一次), `markFinished(path, finished)`, `resumePosition(path)`, `nextEpisode(path)` |
| `MiteMiteImages` (单例) | 图片管线 | `targetSize` (窗口尺寸 × devicePixelRatio, 窗口变化时设), `cacheLimitBytes` (默认 512 MiB), `cacheBytes`, `lastDecodeMs`, `tileSize` (512); `prefetchAround(dirModel, row)` 或 `setFocus([当前, 下一张, 上一张, 下两张, 上两张])`, `isAnimated(path)`, `sourceSize(path)`, `levelForZoom(zoom)`, `levelInfo(path, level)`, `fitUrl(path)`, `tileUrl(path, level, tx, ty)`, `thumbUrl(path)`, `previewUrl(path)` (同一缩略图, 看图页用, 排在所有网格前面), `frameUrl(path, seconds, width)` (进度条悬停预览), `clearCache()` |
| `MiteMiteThumbnails` (单例) | 缩略图 | `maxConcurrency` (默认 2) |

轨道条目: `{id, label, title, lang, codec, selected, external, default, forced}`, `selectTrack("audio"|"sub"|"video", id)`, id 为 -1 关闭. `chapters` 是 mpv 的 `[{title, time}]`, `bufferedRanges` 是 `[{start, end}]` (秒)

## 图片地址

一律用 `MiteMiteImages.fitUrl/tileUrl/thumbUrl` 生成, 不要自己拼. 路径编码为 UTF-8 的 base64url, 中文, 空格, `%` `#` `?` 都不会被 URL 改写

- `image://mitemite/fit/<id>`: 适配窗口的整图. `Image.sourceSize` 给了就按它, 没给按 `targetSize`; 不放大. `asynchronous: true`, `cache: false` (缓存在管线里, 不要再让 Qt 存一份)
- `image://mitemite/tile/<level>/<tx>/<ty>/<id>`: 放大超过适配时的原图分块. level 0 为原始像素, level n 为原图 / 2^n; `level = MiteMiteImages.levelForZoom(zoom)` (zoom 为屏幕像素 / 原图像素), 用 `levelInfo` 得到 `{width, height, cols, rows, tileSize, scale}`, 只请求可见的块, 每块 512 × 512 (边缘更小)
- `image://mitemite/frame/<毫秒>/<宽>/<id>`: 视频进度条悬停预览, 该时间处或之前的关键帧, 缩到给定宽度. 由 `SeekPreview` 供图: 一个私有无头 libmpv 在文件上保持打开 (关键帧跳转, 跳过环路滤波), 只做最新的请求, 排队中被新请求顶掉的回空图; 最近 96 帧缓存; 20 秒无请求关闭文件, 线程只睡在条件变量上
- `image://mitemite/thumb/<id>`: 缩略图, 按 `sourceSize` 的长边选 normal 128 / large 256 / x-large 512 / xx-large 1024; `image://mitemite/preview/<id>` 是同一张, 插到队首
- 取消的请求 (滚出视野, 面板隐藏) 也发一次 `finished()`, 引擎据此回收
- 动图 (GIF, WebP, APNG 等多帧): `fit` 只给第一帧, `MiteMiteImages.isAnimated(path)` 为真时界面改用 `AnimatedImage` (QMovie)

## 设计

- 自然排序: `QCollator` 数字模式, 不区分大小写, 区域取 `LC_ALL` > `LC_COLLATE` > `LANG`; 照 Dolphin 的 `KFileItemModel::stringCompare`: 先比第一个点之前的主名, 再比扩展名, 再按大小写稳定排; 目录在前. 第2话 < 第10话, img2 < img10
- 目录监视: `QFileSystemWatcher` 变化后 150 ms 去抖, 后台重扫, 与当前行做差: 删的就地删, 新的按排序插到二分位置, 已有行不挪动, 不 reset
- 图片管线: libvips `vips_thumbnail` 缩小解码 (JPEG 走 DCT 缩放, 按 EXIF 转正, 内嵌 ICC 转 sRGB), 出 RGBA8888/RGBX8888; 失败退回 `QImageReader` (自动转正, 转 sRGB). 独立 `QThreadPool` (理想线程数的一半, 2 到 4 个). 优先级: 可见分块 40 > 当前 30 > 下一张 20 > 上一张 15 > 下两张 10 > 上两张 5. 每次 `setFocus` 代数加一, 队列里不在新焦点且无人等待的预读用 `tryTake` 撤下, 已开始的解完入缓存; 请求到达时若同图已在预读队列就提到最前. 缓存按字节的 LRU: 适配图 3/4, 分块 1/4. 分块从 random-access 打开的图上 `vips_extract_area`, 已打开的图留 2 张; JPEG 的 level 1 到 3 直接用 `shrink` 载入
- 缩略图: freedesktop 规范, `~/.cache/thumbnails/<flavor>/md5(uri).png`, URI 同 KIO (`QUrl::toEncoded(FullyEncoded)`), 写 `Thumb::URI` `Thumb::MTime` `Thumb::Size` `Thumb::Mimetype` `Software`, 原子写, 0600; 读时 MTime 和 Size 对得上才用, 任一更大的已有档位也可复用 (与 Dolphin 共用). 失败记在 `fail/hx-mitemite/`. 视频: 有 `ffmpegthumbnailer` 用它, 否则 `ffmpeg -ss 10%`, 再否则私有的无头 libmpv 截一帧. 并发 2, 滚出视野的请求开工前丢掉; 队列按到达批次倒序 (相隔 100 ms 以上算新批次, 刚显示的面板先做), `preview/` 最先; 隐藏的面板不发请求 (`MediaListModel.active` 为假时 source 为空)
- 播放: `QQuickFramebufferObject` + mpv OpenGL 渲染 API. 选它而不是 `QQuickRhiItem`, 因为 mpv 只有 OpenGL 渲染 API, FBO 项在 Qt 6.8 到 6.12 都稳定, RHI 项还得自己从 RHI 抠 GL 纹理. 渲染上下文在渲染线程建和释放, 共享 `mpv_handle` 保证先释放上下文再销毁句柄; mpv 的更新回调合并后排队到 GUI 线程 `update()`; 事件用 wakeup 回调排队到 GUI 线程一次取尽. X11/Wayland 显示句柄传给 mpv, VAAPI 可零拷贝
- mpv 配置: 初始化前设默认值, 用户的 `~/.config/mpv/mpv.conf` 可以覆盖: `config=yes`, `hwdec=auto-safe`, `sub-auto=fuzzy`, `keep-open=yes`, 不写也不读 mpv 的 watch_later (初始化后强制 `save-position-on-quit=no` `resume-playback=no`, 启动时删掉旧版的 `~/.local/state/hx-mitemite/watch_later`), 续播只看 progress.json. 初始化后强制: `vo=libmpv`, `sub-ass-override=no` (ASS 样式和卡拉 OK 原样; 用户的 `sub-scale` 为 1 时改为 `scale` 加 `sub-pos=100`, 与 `no` 逐像素相同, 但能用 `setSubtitleLift` 把底部对齐的字幕抬到控制栏上方: 这是 libass 的行位置, 只移动底部对齐的事件, 顶部字幕, `\pos` 和样式不动; 暂停时 mpv 会做一次原地刷新跳转来重画), `input-default-bindings=no`, `input-vo-keyboard=no`, `osc=no`
- 画质增强: `VideoEnhance` 把 (预设, 片源尺寸, 屏幕像素尺寸) 映射成 mpv 选项 (`glsl-shaders`, `deband`); 第一次用预设前记下这两个选项原值 (含 mpv.conf), `off` 还原; 只设和上次不同的值, 窗口缩放不重编着色器, 换片时尺寸为空不动
- 音效: `AudioEffect` 把预设映射成 lavfi 图, 以 `@hxmitemite-fx` 标签接在第一次用预设前的 `af` (含 mpv.conf) 后面; 播放中设 `af` 只重建音频滤镜; mpv 拒绝新链时保留旧链, 下次再试
- 分类: 只看顶层文件, 跳过隐藏文件, 已在目标子目录的不动; 重名加 `-1` `-2`, 移动前再查一次, 绝不覆盖. 先写 `<dir>/.hx-mitemite-undo.json` 再移动, 完成后改写为实际完成的条目; 撤销倒序移回仍在原处的文件, 删掉本次新建且已空的子目录, 删日志
- 番剧: 解析顺序 `SxxEyy` > `第N话/話/集/回` (含中文数字) > `EP/E/Episode N` > ` - N` (取最后一个) > `[N]` (跳过年份) > 去掉分辨率, 编码, 年份等标签后的最后一个数; `SP/OVA/OAD` 记为特别篇排在正片后; 季从 `S2`, `Season 2`, `2nd Season`, `第二季` 取. 进度存 `~/.local/state/hx-mitemite/progress.json`, 播到 92% 或离结尾 2 分钟内 (短片为 10%) 记为看完

## 验证

```sh
cmake -S . -B /tmp/mb -G Ninja && ninja -C /tmp/mb && ctest --test-dir /tmp/mb
/tmp/mb/bench/decode_bench 30   # 首次在 /tmp/mitemite-bench 生成 30 张 8000×6000 大图
```

打开视频要多久 (#81): `HX_MITEMITE_TRACE_OPEN=1` 让播放器把每个阶段 (Qt 起来, 播放页建好, 窗口第一帧, render context, loadfile, 第一帧, 设着色器链, 第一张增强帧) 以 `open-trace <进程启动后毫秒> <阶段>` 打到 stdout; `hx-mitemite --bench-open <视频>` 打开它, 等到增强帧 (或第一帧后 3 秒) 退出. 没有显示器时 `QT_QPA_PLATFORM=offscreen` 也能跑到窗口第一帧 (没有 OpenGL, 之后的阶段不出). mpv 那一段用 `bench/open_bench.py` 在解开的 AppImage 里单独测: libmpv 渲染 API 画进 NVIDIA 的 EGL device (不开窗口, 不出声), 分 `--apply late|async|early|after` 比较着色器链什么时候设

容器内 (aarch64 2 核, libvips 8.16, mpv 0.40) 的一次结果, 30 张共 861 MB, JPEG 约 28 MB, PNG 约 41 MB, 目标 2560×1440:

| 测量 (ms) | n | 中位 | p95 | 最大 |
|---|---|---|---|---|
| (a) 冷解码到屏幕尺寸, JPEG | 24 | 478.34 | 595.36 | 858.88 |
| (a) 冷解码到屏幕尺寸, PNG | 6 | 942.97 | 1201.92 | 1201.92 |
| (a) 管线首张 (冷) | 1 | 484.85 | 484.85 | 484.85 |
| (b) 下一张, 预读已完成 | 29 | 0.01 | 0.01 | 0.03 |
| (b') 下一张, 按住方向键 (每 150 ms 一步) | 30 | 456.84 | 821.74 | 861.07 |

峰值 RSS 624 MB, 结束时管线缓存 316 MB / 512 MB. 正常翻页 (每张看一会儿) 下一张是缓存命中; 按住键连翻时这台 2 核机器每张约 0.5 s 解码追不上 6.7 张/秒, 本机多核 x86 需实测
