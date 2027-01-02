# hx-refine

离线精修档: 后台把一个视频按段交给重模型重渲染, 结果进缓存, 播放器之后切到缓存里的精修视频轨. 独立进程, 不链接进播放器; 设计见 #88 的 s11 评论, 骨架见 #98.

```
tools/hx-refine/install.sh                       # 装进 $XDG_DATA_HOME/hx-refine/venv (uv.lock 锁版本)
hx-refine enqueue video.mp4 [--backend reference] [--param height=1080] [--json]
hx-refine run [--wait] [--once] [--ignore-pause] # 干活; 暂停时退出码 75 (--wait 则等条件解除)
hx-refine status [video.mp4] [--json]            # 播放器轮询这个
hx-refine backends | models | install <model> | cancel <id>
```

## 流水线

- 队列: `$XDG_DATA_HOME/hx-refine/queue.db` (SQLite WAL), 一行 = (源文件快速 key, 后端, 参数); 状态 queued / running / paused / done / failed / cancelled
- 缓存: `$XDG_CACHE_HOME/hx-refine/jobs/<key>/`, key = 视频流 sha256 + 模型 sha256 + 参数 + 流水线版本
- 分段: 每段 `segment_frames` 帧 (默认 300), 前后多取 `context` 帧给后端, 写出时丢掉; 段先 FFV1 无损切出, 后端写出后按 `encoder` 编码 (`x264` 默认, `x265-10`, `nvenc-hevc-10`), 帧率同原片
- 续跑: `manifest.json` 记每段帧区间和 sha256, 重启后校验通过的段跳过; 全部完成后无损拼成 `final.mkv`, 帧数必须等于原片
- 暂停 (每段开始前查): 播放器在播 (`$XDG_RUNTIME_DIR/hx-refine/player-playing` 15 s 内被 touch 过), 用电池, GPU 后端且 GPU ≥ 85 °C 或热降频. 暂停 = 当前段写完后调后端的 close 释放显存, 进程退出
- 同时只有一个 runner (`runner.lock`); 任何失败只记在任务上 (`status` 的 message), 不影响播放

## 后端

一个后端 = 一条命令: 读一段 `{in}`, 写一段 `{out}`, 退出码 0. 占位符依次取自任务参数, `$XDG_CONFIG_HOME/hx-refine/backends.json` 里该后端的 `settings`, 后端默认值; `{model_dir}` 是模型安装目录. 同一文件里写 `argv` 就能加新后端.

| 后端 | 状态 | 需要 |
|---|---|---|
| `reference` | 可用, CPU | ffmpeg (lanczos 缩放到 `height`) |
| `id46` | 已接线, 待 s17 实测定工作流 | `install id46-restore-lora`; settings: `comfyui`, `comfy_python`, `workflow` (API 格式图, LoadImage 的输入写 `{{input_image}}`) |
| `seedvr2` | 已接线, 待 s17 实测定参数 | `install seedvr2-3b`; settings: `seedvr2_python`, `inference_cli` (numz 仓库) |

```json
{"seedvr2": {"settings": {"seedvr2_python": "/path/venv/bin/python", "inference_cli": "/path/inference_cli.py"}}}
```

模型清单 `models.json` 只有 URL + 大小 + sha256; `install` 下载后校验, 不符就删掉报错; 设 `HF_ENDPOINT` 走镜像.

## 测试

`uv run --frozen pytest -q` (要 ffmpeg); 测试把 HOME 和 XDG 目录都指向临时目录.
