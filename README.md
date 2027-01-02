<p align="center">
  <img src="docs/assets/hero.svg" width="100%" alt="HX-MiteMite: KDE Plasma 上的看图与番剧播放; 看板娘坐在放映厅座椅上, 一指把一排大图翻过去, 翻到尽头就是番剧银幕">
</p>

<p align="center">
  <a href="https://github.com/HengXin666/HX-MiteMite/actions/workflows/ci.yml"><img alt="ci" src="https://img.shields.io/github/actions/workflow/status/HengXin666/HX-MiteMite/ci.yml?branch=main&style=flat-square&label=ci&labelColor=120a0f&color=fb7299"></a>
  <a href="https://github.com/HengXin666/HX-MiteMite/actions/workflows/appimage.yml"><img alt="appimage" src="https://img.shields.io/github/actions/workflow/status/HengXin666/HX-MiteMite/appimage.yml?branch=main&style=flat-square&label=appimage&labelColor=120a0f&color=62d6ff"></a>
  <img alt="version 0.1.0" src="https://img.shields.io/badge/version-0.1.0-bc8cff?style=flat-square&labelColor=120a0f">
  <img alt="KDE Plasma Wayland" src="https://img.shields.io/badge/KDE_Plasma-Wayland-1D99F3?style=flat-square&logo=kde&logoColor=white">
  <img alt="Qt 6.8+" src="https://img.shields.io/badge/Qt-6.8%2B-41CD52?style=flat-square&logo=qt&logoColor=white">
  <img alt="libmpv libvips" src="https://img.shields.io/badge/libmpv-libvips-691F69?style=flat-square&logo=mpv&logoColor=white">
  <img alt="next image 0.01 ms" src="https://img.shields.io/badge/下一张-0.01_ms-fb7299?style=flat-square&labelColor=120a0f">
  <a href="LICENSE"><img alt="license MIT" src="https://img.shields.io/badge/license-MIT-fb7299?style=flat-square&labelColor=120a0f"></a>
</p>

<p align="center"><b>图片查看与番剧播放, 给 KDE Plasma (Wayland) 用: 大图秒开, 按住方向键连翻不卡; libmpv 播放, ASS 字幕原样渲染, 番剧记进度</b><br>
<sub>Anime4K 与 ArtCNN 画质增强 · RIFE 实时补帧按实测选档 · 番剧, 真人, 环绕三种音效 · 图片视频一键分类, 可撤销</sub></p>

<p align="center">
  <img src="docs/assets/shots/light-09-grid.jpg" width="49%" alt="明亮主题的网格页: 一个目录里的图片与视频缩略图, 顶上是全部, 图片, 视频筛选和分类整理按钮">
  <img src="docs/assets/shots/dark-05-player.jpg" width="49%" alt="黑夜主题的播放器: 测试视频铺满窗口, ASS 字幕原样渲染 (顶部标题与底部双行字幕), 底部 B 站式控制栏">
</p>

<p align="center"><a href="#快速开始">快速开始</a> · <a href="#用法">用法</a> · <a href="#实测">实测</a> · <a href="#它是怎么工作的">工作原理</a> · <a href="#路线图">路线图</a></p>

---

## 实测

<p align="center"><img src="docs/assets/rife.svg" width="100%" alt="RTX 4080 Laptop 上 RIFE 2x 跟得上的片源帧率: 720p 用 4.6 是 61.4 fps; 1080p 4.6 是 26.8, lite 是 17.2; 1440p 是 14.7 与 10.7; 4K 是 4.8 与 4.0; 以 23.976 fps 番剧为线, 只有 720p 和 1080p 的 4.6 在线以上"></p>

<p align="center"><img src="docs/assets/metrics.svg" width="100%" alt="HX-MiteMite 的四个实测数: 预读命中时下一张 0.01 ms, RIFE 4.6 补帧 50-56 MP/s, 4K 屏 1080p 片源画质增强每帧多 3.5 ms GPU, 每档音效 true peak 不超过 -1 dBTP"></p>

<details>
<summary><b>测量条件与原始结果</b> (补帧见 <code>docs/rife-bench.md</code>, 解码见 <code>docs/core.md</code>)</summary>

补帧: `bench/rife_bench.py` 在解开的 AppImage 里跑播放器的同一条链 (`vs/interpolate.vpy`), 输入是每帧平移 8 px 的合成画面, 不开窗口, 每档一个进程; 机器 RTX 4080 Laptop GPU (12 GB), mpv 0.42.0, 测时桌面照常开着. 结论:

- 4.6 不分倍数, 稳定在 50-56 MP/s (720p 到 1440p); 4.25 lite 32-40 MP/s, 比 4.6 慢约 35%. 4K 两者都只有 4-5 张/秒, 远不够 2x 要的 24 张
- 满帧模式只留估算跟得上的倍数 (1080p 只剩 2x, 720p 3x); 连 2x 都跟不上 (1440p, 4K) 就不开, 显示「此分辨率显卡跟不上」
- 同时请求帧数固定为 4: 比 auto (= CPU 线程数) 快约 30%, 也避开 lite 的显存不足

解码: 容器内 (aarch64 2 核, libvips 8.16, mpv 0.40), 30 张 8000×6000 大图共 861 MB, 目标 2560×1440:

| 测量 (ms) | n | 中位 | p95 | 最大 |
|---|---|---|---|---|
| (a) 冷解码到屏幕尺寸, JPEG | 24 | 478.34 | 595.36 | 858.88 |
| (a) 冷解码到屏幕尺寸, PNG | 6 | 942.97 | 1201.92 | 1201.92 |
| (a) 管线首张 (冷) | 1 | 484.85 | 484.85 | 484.85 |
| (b) 下一张, 预读已完成 | 29 | 0.01 | 0.01 | 0.03 |
| (b') 下一张, 按住方向键 (每 150 ms 一步) | 30 | 456.84 | 821.74 | 861.07 |

峰值 RSS 624 MB, 结束时管线缓存 316 MB / 512 MB. 按住键连翻时这台 2 核机器每张约 0.5 s 解码追不上 6.7 张/秒, 本机多核 x86 需实测

</details>

## 它是怎么工作的

<p align="center"><img src="docs/assets/flow.svg" width="100%" alt="HX-MiteMite 看图管线: DirModel 自然排序, 焦点队列按当前, 下一张, 上一张排优先级, libvips 缩小解码, 字节 LRU 缓存 512 MiB, 最后交给看图页 image://mitemite/fit"></p>

1. **DirModel**: 目录按 Dolphin 的顺序排 (`QCollator` 数字模式, 第2话 < 第10话, 目录在前); 目录变化 150 ms 去抖后后台重扫, 与当前行做差, 已有行不挪动
2. **焦点队列**: 独立线程池里按优先级解码: 可见分块 > 当前 > 下一张 > 上一张 > 下两张 > 上两张; 焦点一变, 没人等的预读就撤下
3. **libvips 解码**: `vips_thumbnail` 直接缩小解码到屏幕尺寸 (JPEG 走 DCT 缩放, 按 EXIF 转正, ICC 转 sRGB); 放大超过适配时只解可见的 512 px 分块
4. **字节 LRU**: 默认 512 MiB, 适配图占 3/4, 分块 1/4; 看图页只用 `image://mitemite/` 地址, 不让 Qt 再存一份
5. **播放**: `QQuickFramebufferObject` 加 mpv OpenGL 渲染 API, `sub-ass-override=no` 保证 ASS 样式和卡拉 OK 原样; 画质增强, 音效, 补帧都是 mpv 选项与滤镜, 切换不重开播放

接口与设计细节见 [docs/core.md](docs/core.md), 音效滤镜链见 [docs/audio-presets.md](docs/audio-presets.md)

## 特性

<p align="center"><img src="docs/assets/features.svg" width="100%" alt="HX-MiteMite 四项特性: 大图秒开连翻不卡, B 站式播放器, 画质补帧音效, 番剧记进度与一键整理"></p>

## 截图

<table>
  <tr>
    <td width="50%"><b>看图与信息面板</b><br><sub>按 I 打开: 位置, 大小, 尺寸, 格式, 修改时间</sub></td>
    <td width="50%"><b>番剧列表</b><br><sub>不带参数打开; 记着每部看到哪一集</sub></td>
  </tr>
  <tr>
    <td><img src="docs/assets/shots/light-08-viewer-info.jpg" alt="明亮主题看图页, 右侧信息面板, 底部缩略图条"></td>
    <td><img src="docs/assets/shots/dark-06-anime.jpg" alt="黑夜主题番剧列表: 三部测试番剧的封面与进度"></td>
  </tr>
  <tr>
    <td><b>网格 (黑夜)</b><br><sub>打开目录进网格, 缩略图按就绪逐张显示</sub></td>
    <td><b>分类整理</b><br><sub>先预览要移动的文件, 再分进 图片/ 视频/, 可撤销</sub></td>
  </tr>
  <tr>
    <td><img src="docs/assets/shots/dark-03-grid.jpg" alt="黑夜主题网格页: 十四个测试文件的缩略图"></td>
    <td><img src="docs/assets/shots/dark-04-classify.jpg" alt="分类整理对话框: 列出每个文件要移到的子目录, 取消与整理按钮"></td>
  </tr>
</table>

<sub>截图由 `scripts/shot-data.sh` 生成的测试数据跑 `hx-mitemite --screenshot-all` 得到</sub>

## 快速开始

安装和更新都只装 CI 产物, 本机不编译. CI 每次合入 main 都发 Release `v<版本>-r<提交数>`; 安装由 HX-UI-Qt 的共享脚本 `hx-appimage-install.sh` (随 Release 一起发) 做: 校验 SHA256, 先跑 `--self-test`, 切换 `~/Apps/HX-MiteMite.AppImage` 软链, 解开到 `~/Apps/.HX-MiteMite/<版本>/` 让菜单项不挂载直接启动, 本应用换下的版本在 `~/Apps/.old` 留最新 3 份 (别的应用的不动); 新版两次启动都没出窗口, 下一次启动就自动回到上一版. 细节见 `docs/UPGRADE.md`

```sh
packaging/install-appimage.sh            # 首次: 装最新 Release, 加开始菜单项和图标, 设为图片和视频的默认打开方式
packaging/install-appimage.sh dist/      # 或装本地的 release 目录 (build-appimage.sh 的 dist/, 或解压的 CI appimage 产物)
curl -fsSL https://github.com/HengXin666/HX-MiteMite/releases/latest/download/update.sh | bash   # 更新; --check 只看版本
packaging/update.sh rollback             # 回到上一版
```

程序里也能更新: 设置 → 更新 检查新版, 下载校验后提示重启, 也能看每个版本的更新日志和任意两个版本之间的改动 (`docs/UPGRADE.md` 应用内更新)

开发构建 (只在开发机或 CI): `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build`

`install-appimage.sh` 经 `packaging/default-apps.sh` 设默认程序: 每个类型连同它的别名一起写进 `~/.config/mimeapps.list` (KDE 双击按规范类型排名, 别名键留着别的程序就可能被抢走), 原值记在 `~/.config/hx-mitemite/default-apps.before` (旧名 HX-Miru 留下的 `~/.config/hx-miru/default-apps.before` 和指向 hx-miru.desktop 的键会一并接管); 撤销用 `packaging/default-apps.sh restore ~/.local/share/applications/hx-mitemite.desktop` (或 `install-appimage.sh --restore-default-apps`). Krita, GIMP, Photoshop 的工程文件仍归各自的编辑器

依赖: Qt 6.8+ (含 Qt Shader Tools), libmpv, libvips, ffmpeg (视频缩略图); 界面组件来自 HX-UI-Qt (CMake 按 tag 拉取)

## 用法

`hx-mitemite <文件|目录>`: 打开图片进入看图, 打开视频直接播放, 打开目录进入网格; 不带参数打开主页 (设置 → 通用: 文件夹浏览 (默认) / 最近播放 / 番剧). 打开文件 Ctrl+O, 打开文件夹 Ctrl+Shift+O, 也可把文件拖进窗口. 设置: 标题栏齿轮或 Ctrl+, ; 主页: Alt+Home; 番剧入口可在 设置 → 番剧 关掉. 加设置分组见 `docs/settings.md`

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

画质增强 (控制栏「画质」): 番剧增强 (Anime4K, 1080p 及以上片源用模式 A, 更低用模式 B), 真人增强 (ArtCNN_C4F16_DS 放大亮度并压块边, KrigBilateral 按亮度放大色度, 去色带), 原画; 番剧在画面放大 1.2 倍以上, 真人只要放大就启用着色器, 4K 屏上 1080p 片源每帧约多 3.5 ms GPU. 番剧目录 (番剧根目录下, 或文件夹名含 番剧 / 001-番 / アニメ / anime 等) 默认番剧增强, 其他视频默认真人增强, 选择按这两类分别记住. 着色器随包装在 `share/hx-mitemite/shaders` (许可证见 `third_party/shaders`)

强度 (番剧增强时出现): 标准, 高 (Anime4K VL, GPU 约为标准的 3 倍). 补帧 (AppImage 才有): 关, 2x, 满帧 (按屏幕刷新率取最大整数倍, 最多 8 倍); 用 RIFE (番剧 rife-v4.6, 其他 rife-v4.25-lite, ncnn Vulkan) 经 mpv 的 vapoursynth 滤镜实时插帧, 镜头切换处不插. 档位按 `bench/rife_bench.py` 在 RTX 4080 Laptop 上的实测 (`docs/rife-bench.md`) 先筛掉跟不上的倍数: 23.976 fps 的番剧 1080p 只开 2x, 720p 最多 3x, 1440p 与 4K 不开 (显示「此分辨率显卡跟不上」); 其他视频的 rife-v4.25-lite 在 1080p 跟不上 2x, 改用 rife-v4.6. 掉帧超过一成或音画差 0.2 秒以上连续 4 秒, 自动降一档 (满帧 → 减半 → 2x → 关), 重新选择或换分辨率后再试. 这套依赖 (带 VapourSynth 的 libmpv v0.41.0, VapourSynth R73, RIFE 插件与模型, Python 标准库) 由 `packaging/build-deps.sh` 从钉死的提交构建并随 AppImage 打包, 许可证在 `share/hx-mitemite/licenses`. 强度和补帧同样按番剧 / 其他视频分别记住

音效 (控制栏「音效」): 番剧音效 (对白提亮, 响度缓慢拉平, 保留音乐动态), 真人音效 (人声增强, 响度拉平), 环绕 (5.1 / 7.1 经随包 HRIR 渲成耳机虚拟环绕), 原声; 切换不重开播放, 每档以限幅收尾 (true peak <= -1 dBTP), 按番剧 / 其他分别记住. 滤镜链与实测见 `docs/audio-presets.md`, HRIR 许可证见 `third_party/sofa`

| 播放 | |
|---|---|
| 空格 / 单击 | 播放暂停 (画面中央闪一下图标) |
| ← → (Shift) | 后退 / 前进 5 秒 (60 秒); 按住 → 临时倍速, 按住时 ↑ ↓ 换档 |
| ↑ ↓ / 滚轮 | 音量 (中央小提示 "音量 60%") |
| [ ] / Backspace | 减速 加速 / 恢复 1× |
| j / J | 下一个 / 上一个字幕 |
| z / Z | 字幕提前 / 延后 0.1 秒 (底栏设置里 50 ms 精调) |
| g / G | 字幕放大 / 缩小 |
| r / R | 字幕上移 / 下移 |
| Shift+Backspace | 字幕延迟, 字号, 位置复位 |
| a | 切换音轨 |
| s | 截图到 ~/Pictures/HX-MiteMite |
| n / p | 下一集 / 上一集 |
| PgUp PgDn / 中键 (Shift+中键) | 上一章 / 下一章 |
| Ctrl+→ | 跳过正在播的片头 / 片尾 |
| b / Ctrl+B / B | 加书签 / 加书签并写备注 / 书签列表 |
| l / L | A-B 循环: 设 A 点, 设 B 点, 关闭 / 清除 |
| 双击 | 全屏 |
| Esc | 关闭弹出菜单 / 退出全屏 / 返回 |
| 右键 / Menu | 右键菜单: 打开文件, A-B 循环, 书签, 音轨 (加载外挂音轨), 字幕 (加载字幕, 字幕调节: 延迟 / 字号 / 位置 / 复位), 倍速, 章节与片头 (上一章, 下一章, 跳过, 标记片头片尾), 画面 (画质增强, 补帧, 缩放, 对比), 截图, 全屏, 属性信息 (I) |

任何页面 `Ctrl+K` 或 `Ctrl+Shift+P` 打开命令面板, 搜索并执行当前页面能用的动作; 上面所有快捷键都可在 设置 → 快捷键 改绑 (冲突会提示, 可恢复默认), 存在 `~/.config/hx-mitemite/keys.ini`. 新功能怎么接入见 `docs/actions.md`

外挂字幕与音轨: 同目录或 Subs / 字幕 / SC / TC 子目录里名字相同或集数相同的字幕和 .mka 随视频加载, `.sc` / `.tc` / `.chs` / `.cht` / `.jp` / `[简日]` 显示成 简体 / 繁体 / 日文 / 简日双语, 简体排最前; 字幕或音轨文件拖进窗口即加载. 按番剧记住: 一集里换过的音轨语言, 字幕轨, 字幕延迟, 音量, 倍速, 同一文件夹的下一集自动套用 (设置 → 字幕与音轨 可关). 细节见 `docs/subtitles.md`

## 项目进展

<p align="center"><img src="https://raw.githubusercontent.com/HengXin666/HX-MiteMite/readme-stats/stats.svg" width="100%" alt="HX-MiteMite 进展卡: 提交数, 合入的 PR, 净增代码行, 活跃天数, 净代码行折线与每日提交柱, 右下角看板娘抱着爆米花按遥控器"></p>

<sub>由 `.github/workflows/readme-stats.yml` 在每次合入和每周一从 git 历史重画, 发到孤儿分支 `readme-stats`, 不往 main 加提交</sub>

## 路线图

- [x] 第一版: 看图 + 番剧播放 (#2)
- [x] AppImage 进 ~/Apps 与开始菜单 (#5)
- [x] 返回到所在文件夹, 单实例, 视频窗口贴合与缩放, 设为默认程序 (#7, #8)
- [x] 画质增强: 番剧 (Anime4K) / 真人 (ArtCNN + KrigBilateral) 两档预设 (#11, #91)
- [x] 缩略图按就绪逐张显示, 隐藏面板不抢缩略图队列 (#12)
- [x] 实时补帧 (RIFE) 与 Anime4K 高档 (#17)
- [x] 音效预设: 番剧 / 真人 / 环绕 / 原声 (#18)
- [x] 补帧档位按实测筛 (#20)
- [ ] 还没有排期, 欢迎开 issue

## 开发

```sh
cmake -S . -B build -G Ninja -DFETCHCONTENT_SOURCE_DIR_HXUIQT=<HX-UI-Qt 检出>
cmake --build build && ctest --test-dir build
scripts/shot-data.sh && build/src/ui/hx-mitemite --screenshot-dir /tmp/shots --screenshot-all
```

核心库的接口和设计见 `docs/core.md`

| 目录 | 内容 |
|---|---|
| `src/core` | `mitemitecore` 静态库: 目录模型, 图片管线, 缩略图, libmpv 播放项, 画质与音效, 补帧, 分类整理, 番剧进度 |
| `src/ui`, `qml` | 看图, 网格, 播放器, 番剧列表 |
| `vs` | 补帧用的 VapourSynth 脚本 (`interpolate.vpy`) |
| `bench` | `decode_bench` 解码基准, `rife_bench.py` 补帧基准 |
| `packaging` | AppImage, 依赖构建 (`build-deps.sh`), 源码安装, desktop 文件与图标 |
| `third_party` | 着色器 (`shaders`) 与 HRIR (`sofa`), 各带许可证 |
| `docs` | [core.md](docs/core.md) 核心库, [rife-bench.md](docs/rife-bench.md) 补帧实测, [audio-presets.md](docs/audio-presets.md) 音效 |

## 参与贡献

- 先开 issue 说清要解决什么, 一个 PR 对应一个 issue, 分支从 `main` 开
- 提交前 `ctest` 全过; 界面改动附 `--screenshot-all` 的截图; 性能数字写清机器, 命令和片源 (照 `docs/rife-bench.md`)
- PR 正文写 `## Why` 与 `Closes #N`, CI 绿后 squash 合入
- README 的卡片 (`docs/assets/*.svg`) 由 `docs/assets/showcase.json` 生成, 不手改 SVG: 改 json 后按 HX-Home skill `hx-readme-showcase` 跑 `showcase.py`, 补帧柱图跑 `python3 docs/assets/signature.py docs/assets/showcase.json --skill <skill 目录>`

## 许可

[MIT](LICENSE). 随包分发的第三方着色器与 HRIR 的许可证在 `third_party/shaders`, `third_party/sofa`, AppImage 里的依赖许可证在 `share/hx-mitemite/licenses`.

---

<p align="center">
  <img src="docs/assets/art/sticker.png" width="96" alt="看板娘一手抱着爆米花桶, 一手按遥控器">
  <br><sub>看板娘抱着爆米花按下一集: 片尾右下角的「即将播放」就是她按的</sub>
</p>
