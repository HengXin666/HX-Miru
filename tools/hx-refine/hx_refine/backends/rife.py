"""rife post step: RIFE frame interpolation to a target rate, with the player's own RIFE (ncnn Vulkan VapourSynth
plugin librife.so and its models), on one segment

    python3 rife.py IN OUT --num N --den D --plugin librife.so --model DIR [--frames F]

Output has ceil(frames * N / D) frames at the source rate * N / D; frames across a scene cut are repeated, not blended
(same rule as vs/interpolate.vpy). Needs a python with the vapoursynth module (the system one); frames come in as
planar RGB (gbrp) on an ffmpeg pipe and leave the same way into a lossless intermediate"""

import argparse
import json
import subprocess
import sys
import threading

OUT_ENC = ["-c:v", "hevc_nvenc", "-preset", "p4", "-tune", "lossless", "-pix_fmt", "yuv444p"]


def probe(path: str) -> tuple[int, int, str, int]:
    r = subprocess.run(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-count_packets",
            "-show_entries",
            "stream=width,height,r_frame_rate,nb_read_packets",
            "-of",
            "json",
            path,
        ],
        capture_output=True,
        text=True,
        check=True,
    )
    s = json.loads(r.stdout)["streams"][0]
    return int(s["width"]), int(s["height"]), s["r_frame_rate"], int(s["nb_read_packets"])


def run(a):
    import numpy as np
    import vapoursynth as vs

    core = vs.core
    core.num_threads = 2
    if not hasattr(core, "rife"):
        core.std.LoadPlugin(a.plugin)
    w, h, rate, frames = probe(a.src)
    num, den = (int(x) for x in rate.split("/"))
    plane = w * h
    dec = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-nostdin", "-i", a.src, "-f", "rawvideo", "-pix_fmt", "gbrp", "-"],
        stdout=subprocess.PIPE,
    )
    cache: dict[int, bytes] = {}
    lock = threading.Lock()
    state = {"next": 0}

    def fetch(n: int) -> bytes:
        with lock:
            while n >= state["next"]:
                b = dec.stdout.read(plane * 3)
                if len(b) < plane * 3:
                    b = cache[state["next"] - 1]  # short read: repeat the last frame
                cache[state["next"]] = b
                cache.pop(state["next"] - 48, None)
                state["next"] += 1
            if n not in cache:
                raise RuntimeError(f"rife: frame {n} already dropped from the window")
            return cache[n]

    def fill(n, f):
        b = fetch(n)
        out = f.copy()
        src = np.frombuffer(b, np.uint8).reshape(3, h, w)
        # gbrp order is G, B, R; RGB24 planes are R, G, B
        for p, off in ((0, 2), (1, 0), (2, 1)):
            np.asarray(out[p])[:] = src[off]
        return out

    blank = core.std.BlankClip(format=vs.RGB24, width=w, height=h, length=frames, fpsnum=num, fpsden=den)
    clip = core.std.ModifyFrame(blank, blank, fill)
    rgb = core.resize.Point(clip, format=vs.RGBS)
    small = core.resize.Bilinear(clip, 160, 90, format=vs.GRAYS, matrix_s="709")
    stats = core.std.PlaneStats(small, small[1:] + small[-1])

    def mark_cut(n, f):
        o = f[0].copy()
        o.props["_SceneChangeNext"] = 1 if f[1].props["PlaneStatsDiff"] > 0.12 else 0
        return o

    rgb = core.std.ModifyFrame(rgb, clips=[rgb, stats], selector=mark_cut)
    rgb = core.rife.RIFE(rgb, model_path=a.model, factor_num=a.num, factor_den=a.den, sc=True, gpu_id=a.gpu)
    out = core.resize.Point(rgb, format=vs.RGB24)
    onum, oden = num * a.num, den * a.den
    enc = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-nostdin", "-y", "-f", "rawvideo", "-pix_fmt", "gbrp"]
        + ["-s", f"{w}x{h}", "-framerate", f"{onum}/{oden}", "-i", "-"]
        + OUT_ENC
        + [a.dst],
        stdin=subprocess.PIPE,
    )
    n = 0
    for f in out.frames():
        for p in (1, 2, 0):
            enc.stdin.write(np.ascontiguousarray(np.asarray(f[p])).tobytes())
        n += 1
    enc.stdin.close()
    dec.stdout.close()
    dec.wait()
    if enc.wait() or n == 0:
        raise SystemExit(f"rife: encode failed after {n} frames")
    print(f"rife: {frames} -> {n} frames at {onum}/{oden}", file=sys.stderr)


def main(argv=None):
    ap = argparse.ArgumentParser(prog="rife")
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--num", type=int, required=True)
    ap.add_argument("--den", type=int, default=1)
    ap.add_argument("--plugin", required=True)
    ap.add_argument("--model", required=True)
    ap.add_argument("--gpu", type=int, default=0, help="Vulkan device index (rife list_gpu=1 shows them)")
    run(ap.parse_args(argv))


if __name__ == "__main__":
    sys.exit(main())
