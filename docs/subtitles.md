# 字幕与音轨

播放器里字幕的延迟, 字号, 位置, 外挂字幕 / 音轨的加载, 以及按番剧记住. 代码: `src/core/ExternalTracks.*` (匹配), `src/core/SeriesMemory.*` (记忆), `MpvCore` (挂到 mpv), `qml/PlayerTracks.qml` (快捷键, 拖放, 记忆的读写), `qml/SubtitleTuner.qml` (底栏设置弹层), `qml/SettingsGroupSubtitles.qml` (设置页).

## 延迟, 字号, 位置

| 键 | 作用 | mpv 属性 |
|---|---|---|
| z / Z | 提前 / 延后 0.1 秒; 底栏 设置 → 字幕 → 延迟 每次 50 ms | `sub-delay` |
| g / G | 放大 / 缩小 10% (50% 到 300%) | `sub-scale` |
| r / R | 上移 / 下移画面高度的 1% (下移 10% 到上移 50%) | `sub-pos` |
| Shift+Backspace | 三项复位 | |

每次改动 OSD 显示当前值. 字号和位置是全局设置 (`subtitles/scale`, `subtitles/offset`, 存 `hx-mitemite.ini`), 所有视频一样; 延迟属于当前视频, 换文件时回到 mpv.conf 的 `sub-delay` (默认 0), 再由按番剧记住恢复.

- 位置和底栏让位合成一个 `sub-pos`: `100 - 上移 - 底栏抬升`. 抬升只在 `sub-ass-override=scale` 时生效 (mpv.conf 没设 `sub-scale` 的默认情况), 此时字号同样缩放 ASS.
- mpv.conf 里设了 `sub-scale` 时, 没动过字号就不覆盖它.

## 外挂字幕与音轨

播放器每次加载视频前, `external::scan` 列出视频所在目录和名为 `Sub(s)` / `Subtitle(s)` / `字幕` / `SC` / `TC` / `CHS` / `CHT` / `简体` / `繁体` / `Audio(s)` / `音轨` / `音频` 的子目录 (一层), 设成 mpv 的 `sub-files` / `audio-files`, mpv 再按自己的规则选默认轨. 一个文件算这一集的, 满足其一:

1. 名字: 去掉语言后缀和扩展名后, 包含视频名 (同 mpv 的 `sub-auto=fuzzy`), 或是视频名在词边界处的前缀 (`标题 - 01.chs.ass` 配 `标题 - 01 [1080p].mkv`; `标题 - 1` 不算 `标题 - 10` 的前缀);
2. 集数: 季和集号相同 (`EpisodeParser`), 且目录里没有别的视频是这一集号 (两部番放一起时不按集号猜);
3. 目录里只有这一个视频: 所有字幕 (不含音频, 免得把 OST 当音轨).

VobSub 只挂 `.idx`. 音频扩展名: mka flac aac ac3 eac3 dts opus ogg m4a mp3 wav thd.

语言: 先看末尾的点分后缀 (可以连着几个), 再看名字里的方括号标签, 都没有时看所在子目录名.

| 写法 | 显示 | 代码 |
|---|---|---|
| sc chs gb zh-Hans zh-CN 简 简体 简中 | 简体 | zh-Hans |
| tc cht big5 zh-Hant zh-TW zh-HK 繁 繁体 繁體 | 繁体 | zh-Hant |
| zh chi zho 中文 | 中文 | zh |
| jp ja jpn 日文 | 日文 | ja |
| en eng | 英文 | en |
| sc&jp chs_jp jpsc [简日] | 简日双语 / 日简双语 | zh-Hans |

字幕按 简体, 繁体, 中文, 日文, 英文, 其他 排序, 同语言里名字匹配的在集数匹配的前面; mpv 偏好外挂轨, 所以有简体外挂时默认就是它. 外挂轨在菜单里显示文件名, 认出语言时前面加标签: `[简体] 标题 - 01.sc.ass`. 内封轨的语言码显示成中文名 (`jpn` 日语, `chi` 中文, `eng` 英语; 标题里有 简 / 繁 时是 简体中文 / 繁体中文), 没有标题的轨用语言名当标题; 音轨菜单里当前那条前面打 ✓.

手动加载: 底栏 字幕 → 加载字幕…, 底栏 设置 → 加载外挂音轨…, 或把字幕 / 音轨文件拖进播放窗口 (`sub-add` / `audio-add`, 加载后选中).

## 按番剧记住

一个文件夹算一部番. 播放时, 加载完 0.6 秒后开始记: 之后音轨, 字幕轨 (含关闭字幕), 字幕延迟, 音量, 倍速有变化, 停 0.8 秒或换集时写进 `$XDG_STATE_HOME/hx-mitemite/series.json` (`StateFile`, 最多 500 部, 旧的先删). 下一集 `fileLoaded` 时读出来套用:

- 轨道不按 id 记, 按 `{语言, 标题, 是否外挂}`; 挑轨时语言必须相同 (容器的 `chi` 靠标题里的 简 / 繁 / CHS / BIG5 分出简繁), 标题和外挂与否决定同语言里的哪一条; 没有语言时按标题. 下一集没有对得上的轨就不动 mpv 的默认选择.
- 只套用记过的项: 只调过音量的番剧, 轨道仍由 mpv 选.
- 设置 → 字幕与音轨 → 记住每部番的音轨和字幕 关掉后, 不读也不写; 「清除」删掉所有记录.

## 给别处用的接口

`PlayerPane` 的 `loadExternalSubtitle(path)`, `loadExternalAudio(path)`, `loadExternalTrack(path)` (按扩展名): 把文件挂到正在播的视频上并在 OSD 提示, 类型不对返回 `false`. 主窗口的拖放打开可以先试 `loadExternalTrack`, 返回 `false` 再当视频打开. 播放器自己的 `DropArea` 在 `PlayerTracks` 里, 只接字幕和音轨.

按番剧记住只用 `series.json` (App 自己的存储), 不依赖 mpv 的 watch_later.
