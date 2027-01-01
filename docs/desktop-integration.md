# 桌面集成: MPRIS2、空闲抑制、退出信号、org.hx.MiteMite1

HX-MiteMite 播放视频时在会话总线上是一个普通的媒体播放器: Plasma 媒体小部件、锁屏、键盘媒体键、KDE Connect 和 HX-Island 灵动岛 (内置 mpris provider) 都能看到并控制它; 播放中屏幕不变暗不锁屏, HX-Tokei 不把看番记成空闲; 注销、`systemctl stop`、`kill`、Ctrl-C 结束时先存进度. 另有一个自己的接口 `org.hx.MiteMite1` 给脚本和 agent 查状态、后台抓帧.

代码在 `src/desktop/` (静态库 `mitemitedesktop`, Qt6::DBus):

| 文件 | 作用 |
|---|---|
| `MediaSession` | 系统看到的那一个播放器. 播放页经 `qml/MediaSessionLink.qml` 把 `MpvItem` 挂上来 (只在播放页可见且有视频时), 连同标题、番剧名、有没有上/下一集. 下面三个都只读写它 |
| `Mpris` + `MprisAdaptors` | MPRIS2, 结构照 HXLoLi-Studio `src/mpris/` |
| `IdleInhibitor` | 播放中抑制空闲 |
| `ControlBus` | `org.hx.MiteMite1` |
| `QuitGuard` | SIGTERM / SIGINT / SIGHUP |
| `DesktopBus` | 把前三个挂到会话总线, `main.cpp` 只建它一个 |

截图器、基准和 `--self-test` 不上总线 (`main.cpp` 的 `tool`), 但 `MediaSession` 一直在, QML 里的 `MediaSession` 总有定义.

## MPRIS2

服务名 `org.mpris.MediaPlayer2.hx_mitemite`, 对象 `/org/mpris/MediaPlayer2`. 另开一个实例 (`--new-window`) 时按规范用 `org.mpris.MediaPlayer2.hx_mitemite.instance<pid>`.

- **只在有视频时占用服务名.** 看图、文件夹、设置页不出媒体卡; 视频关掉 2 秒后放掉名字 (切集不闪).
- `org.mpris.MediaPlayer2`: `Raise` (把窗口提到前面, 同第二次启动), `Quit` (存进度后退出), `Identity` = `HX-MiteMite`, `DesktopEntry` = `hx-mitemite`, `SupportedUriSchemes` = `file`.
- `org.mpris.MediaPlayer2.Player`:
  - `Play` `Pause` `PlayPause`; `Stop` = 暂停并离开播放页 (同播放页的返回, 进度已存).
  - `Next` `Previous` = 播放页的上一集/下一集 (N/P), `CanGoNext`/`CanGoPrevious` 跟随同目录剧集列表.
  - `Seek(offset)` `SetPosition(trackid, pos)` (track id 不对按规范忽略), `Position` 可读, 跳转后发 `Seeked` (位置比按时间外推偏离 1 秒以上即算跳转; `Position` 不进 PropertiesChanged, 这是规范).
  - `Volume` 可写, 1.0 = mpv 的 100%, 上限 1.3 (播放器自己的 130%).
  - `Rate` 可写, `MinimumRate` 0.25, `MaximumRate` 4 (同播放器倍速范围); 写 0 等于暂停.
  - `Metadata`: `mpris:trackid` (路径的 md5), `xesam:title` (`第 3 話  <内封标题>`, 不是番剧时为文件名), `xesam:album` 和 `xesam:artist` (番剧文件夹名), `xesam:url`, `mpris:length`, `mpris:artUrl`.
  - **封面是当前帧缩略图**: 打开文件 1.5 秒后 (已跳到续播点), 由 `MpvFrameGrab` 在工作线程用一个私有无窗口 mpv 解出当前位置一帧, 缩到 512 px 存 `$XDG_CACHE_HOME/hx-mitemite/mpris/cover-<md5>.jpg`; 换文件或关掉时删.
- 同一轮事件循环里的变化合成一条 `PropertiesChanged`, 只发变了的属性.

```sh
playerctl -p hx_mitemite status
playerctl -p hx_mitemite metadata
gdbus call --session --dest org.mpris.MediaPlayer2.hx_mitemite --object-path /org/mpris/MediaPlayer2 \
  --method org.mpris.MediaPlayer2.Player.PlayPause
```

## 播放时抑制空闲

libmpv 渲染模式下 mpv 不会自己挡屏保. `IdleInhibitor` 在 `MediaSession` 处于播放 (有视频、没暂停、没到结尾) 时:

1. 先调桌面 portal `org.freedesktop.portal.Inhibit.Inhibit("", 8 /*idle*/, {reason: "正在播放视频"})`, 记下返回的 Request 对象;
2. portal 不在时退回 `org.freedesktop.ScreenSaver.Inhibit("hx-mitemite", "正在播放视频")`, 记下 cookie;
3. 暂停、停止、离开播放页、切到别的页面时过 1 秒释放 (`Request.Close` / `UnInhibit(cookie)`); 1 秒内又播放就不放 (切集不闪). 退出时同步释放.

状态机 Released → Requesting → Held → Released: 请求在路上时暂停了, 回复一到就释放. 两个服务都不答时记一次警告, 下次从暂停回到播放再试. 程序崩溃时两个服务都会因总线连接断开自动释放.

## 退出信号存进度

`QuitGuard` 接 SIGTERM (注销、systemd、webx 停止)、SIGINT (Ctrl-C)、SIGHUP. 信号处理函数只往 socketpair 写一个字节, 事件循环里读到后走 `quitSaving()`:

1. `MediaSession::saveProgress` 把当前位置写进 `$XDG_STATE_HOME/hx-mitemite/progress.json` (尊重「记录播放历史」);
2. 关掉所有窗口 (`Main.qml` 的 `onClosing` 照常存窗口位置, 再存一次进度无害);
3. 退出码 0 (升级契约第 5 条).

会话管理器的 `commitDataRequest` 也存一次进度. MPRIS `Quit` 走同一条路.

## org.hx.MiteMite1

服务名 `org.hx.MiteMite1`, 对象 `/org/hx/MiteMite1`, 接口 `org.hx.MiteMite1`:

| 方法 | 返回 | 说明 |
|---|---|---|
| `Status()` | `s` JSON | `{"state":"playing"\|"paused"\|"stopped","file","title","album","position","duration","paused","speed","volume","muted"}`, 秒/百分比 |
| `Open(s path)` | `b` | 绝对路径的文件或文件夹, 同第二次启动把文件交给窗口; 不存在时报 `InvalidPath` |
| `GrabFrame(s out)` | `s` 写出的路径 | 当前视频当前位置的一帧 (不带字幕), 私有无窗口 mpv 在工作线程解码, 屏幕上不出现任何东西; 写成 png/jpg/webp |

`GrabFrame` 的输出只许在 `/tmp`、`$XDG_RUNTIME_DIR`、`~/.cache`、图片目录下已存在的文件夹里, 扩展名必须是图片, 不跟随符号链接, 免得它成为任意写文件的入口. 错误名: `org.hx.MiteMite1.Error.NoVideo` (没在放视频)、`InvalidPath`、`Failed` (解码或写文件失败). 4K 文件解一帧约 1 秒, gdbus 默认超时 25 秒够用.

```sh
gdbus call --session --dest org.hx.MiteMite1 --object-path /org/hx/MiteMite1 --method org.hx.MiteMite1.Status
qdbus6 org.hx.MiteMite1 /org/hx/MiteMite1 org.hx.MiteMite1.GrabFrame /tmp/mitemite-frame.png
```

**给 agent 的约定**: `Status()` 和 `GrabFrame()` 是只读检查, 随时可用. `Open()` 和 MPRIS 的播放控制会改变主人正在看的东西, 只在主人明确要求时调用.

## 测试

都在私有会话总线上跑 (`dbus-run-session`), ctest 自动包好:

- `tst_desktop` (Qt Test): 另一条总线连接当客户端, 验 MPRIS 全部方法和属性、Seeked、封面文件、服务名随视频来去; 用假 portal 和假 ScreenSaver 验空闲抑制的配对和 portal 优先; `org.hx.MiteMite1` 的 Status/Open/GrabFrame 和各种错误; SIGTERM 到达事件循环, 进度写进 progress.json.
- `dbus_smoke` (`tests/dbus/smoke.sh`): 起无窗口宿主 `mitemite-bus-host` (同 `main.cpp` 的装配, 无头 libmpv), 用 **gdbus 和 qdbus** 调一遍接口并断言, 最后发 SIGTERM, 查退出码 0、progress.json 里的位置、总线名已消失.

```sh
ctest --test-dir build -R 'tst_desktop|dbus_smoke' --output-on-failure
dbus-run-session -- tests/dbus/smoke.sh build/src/desktop/mitemite-bus-host
```

没有 `dbus-run-session` 时 `tst_desktop` 直接跑并跳过 (不伪造总线), `dbus_smoke` 不注册. CI 装 `dbus-daemon`、`libglib2.0-bin`.

真机才能验的: 灵动岛卡片外观与进度外推, KDE 媒体键/锁屏控件, PowerDevil 实际不息屏, 注销时 KDE 发的是 SIGTERM 还是关窗.
