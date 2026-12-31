"""补帧 throughput: the player's RIFE chain (vs/interpolate.vpy) on a synthetic moving clip, no window, no sound.

Runs inside an extracted AppImage, with its Python module and RIFE plugin, under a Python 3.12 the way
packaging builds VapourSynth (uv python works):

    R=/tmp/x/squashfs-root/usr
    LD_LIBRARY_PATH=$R/lib python3.12 bench/rife_bench.py --usr $R --size 3840x2160 --model lite --factor 2

Prints one JSON line: output frames per second after the warm-up (model load, first frames), the source frame
rate that keeps up with, and whether that is real time for a 23.976 fps source at this factor.
"""

import argparse
import json
import os
import sys
import time

SOURCE_FPS = 24000 / 1001
MODELS = {"anime": "rife-v4.6_ensembleFalse", "lite": "rife-v4.25-lite_ensembleFalse"}


def main():
    t_start = time.monotonic()
    ap = argparse.ArgumentParser()
    ap.add_argument("--usr", required=True, help="the AppImage's usr directory")
    ap.add_argument("--size", default="1920x1080")
    ap.add_argument("--model", choices=sorted(MODELS), default="anime")
    ap.add_argument("--factor", type=int, default=2)
    ap.add_argument("--uhd", choices=["auto", "on", "off"], default="auto", help="auto: on above 1080p, as the app")
    ap.add_argument("--seconds", type=float, default=6.0, help="measuring time after the warm-up")
    ap.add_argument("--budget", type=float, default=8.5,
                    help="seconds from start to stop by, whatever loading took (runs sit under timeout 10)")
    ap.add_argument("--gpu", type=int, default=-1, help="ncnn GPU index, -1 for the plugin's default")
    ap.add_argument("--gpu-thread", type=int, default=0, help="the plugin's gpu_thread, 0 for its default (2)")
    ap.add_argument("--stage", choices=["full", "prep"], default="full",
                    help="prep: the chain without RIFE, to see what the CPU side alone costs")
    ap.add_argument("--prefetch", type=int, default=0, help="frames requested ahead, 0 for the CPU count")
    ap.add_argument("--verbose", action="store_true")
    ap.add_argument("--list-gpu", action="store_true")
    a = ap.parse_args()

    sys.path.insert(0, os.path.join(a.usr, "lib/python3.12/lib-dynload"))
    import vapoursynth as vs

    core = vs.core
    core.std.LoadPlugin(os.path.join(a.usr, "lib/vapoursynth/librife.so"))
    if a.list_gpu:
        core.rife.RIFE(core.std.BlankClip(format=vs.RGBS, width=64, height=64, length=2), list_gpu=True).get_frame(0)
        return
    w, h = (int(v) for v in a.size.split("x"))
    uhd = h > 1080 if a.uhd == "auto" else a.uhd == "on"

    # stripes and blocks that move 8 px a frame, so every pair needs real flow (and no scene cut fires)
    shifts = 16

    def blank(width, height, luma, chroma=128):
        return core.std.BlankClip(format=vs.YUV420P8, width=width, height=height, length=1, color=[luma, chroma, 255 - chroma],
                                  fpsnum=24000, fpsden=1001)

    row = core.std.StackHorizontal([blank(64, 120, 40 + (k * 53) % 180, 64 + (k * 37) % 128)
                                    for k in range((w + 8 * shifts) // 64 + 2)])
    base = core.std.StackVertical([row.std.Crop(left=(r * 24) % 64, right=64 - (r * 24) % 64 + 64)
                                   for r in range(h // 120 + 1)])
    base = base.std.Crop(right=base.width - w - 8 * shifts, bottom=base.height - h)
    clip = core.std.Splice([base.std.Crop(left=8 * k, right=8 * (shifts - k)) for k in range(shifts)])
    clip = clip.std.Loop(100000 // shifts)

    # the same chain as vs/interpolate.vpy
    matrix = "709" if h >= 720 else "170m"
    rgb = core.resize.Bicubic(clip, format=vs.RGBS, matrix_in_s=matrix)
    small = core.resize.Bilinear(clip, 160, 90, format=vs.GRAYS, matrix_in_s=matrix)
    stats = core.std.PlaneStats(small, small[1:])

    def mark_cut(n, f):
        out = f[0].copy()
        out.props["_SceneChangeNext"] = 1 if f[1].props["PlaneStatsDiff"] > 0.12 else 0
        return out

    rgb = core.std.ModifyFrame(rgb, clips=[rgb, stats], selector=mark_cut)
    kw = {"model_path": os.path.join(a.usr, "share/hx-mitemite/vs/models", MODELS[a.model]),
          "factor_num": a.factor, "factor_den": 1, "sc": True, "uhd": uhd}
    if a.gpu >= 0:
        kw["gpu_id"] = a.gpu
    if a.gpu_thread > 0:
        kw["gpu_thread"] = a.gpu_thread
    if a.stage == "full":
        rgb = core.rife.RIFE(rgb, **kw)
    else:
        a.factor = 1
    out = core.resize.Bicubic(rgb, format=clip.format.id, matrix_s=matrix)

    t0 = time.monotonic()
    setup = t0 - t_start  # import, plugin and model load, Vulkan pipelines
    warm = 4 * a.factor  # model load and the first source frames
    start = first = None
    n = 0
    log = (lambda *m: print(f"[{time.monotonic() - t_start:6.2f}]", *m, file=sys.stderr, flush=True)) if a.verbose \
        else (lambda *m: None)
    log("setup", round(setup, 2))
    for i, _ in enumerate(out.frames(prefetch=a.prefetch or os.cpu_count() or 8)):
        now = time.monotonic()
        if i < 3 or i % 20 == 0:
            log("frame", i)
        if i == 0:
            first = now - t0
        if i == warm:
            start = now
        if start is not None and (now - start >= a.seconds or now - t_start >= a.budget):
            n = i - warm
            break
        if start is None and now - t_start >= a.budget:
            break
    row = {"size": a.size, "model": a.model, "factor": a.factor, "uhd": uhd, "stage": a.stage,
           "gpu_thread": a.gpu_thread or 2, "prefetch": a.prefetch or os.cpu_count(), "setup_s": round(setup, 2),
           "first_frame_s": first and round(first, 2)}
    if start is None:  # never got past the warm-up
        row.update(frames=0, out_fps=0.0, warmup_incomplete=True)
    else:
        elapsed = time.monotonic() - start
        fps = n / elapsed if elapsed > 0 else 0.0
        row.update(frames=n, out_fps=round(fps, 1), source_fps=round(fps / a.factor, 1),
                   realtime_23976=fps >= SOURCE_FPS * a.factor)
    print(json.dumps(row), flush=True)
    os._exit(0)  # skip tearing down the in-flight requests


if __name__ == "__main__":
    main()
