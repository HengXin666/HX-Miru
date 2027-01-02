"""ffprobe / ffmpeg helpers: probing, hashing, cutting frame-exact segments, encoding and joining them"""

import hashlib
import json
import os
import subprocess
from dataclasses import dataclass
from fractions import Fraction
from pathlib import Path

FFMPEG = ["ffmpeg", "-hide_banner", "-nostdin", "-v", "error", "-y"]
FAST_KEY_CHUNK = 16 << 20


class MediaError(RuntimeError):
    pass


def _run(cmd: list[str], **kw) -> subprocess.CompletedProcess:
    r = subprocess.run(cmd, capture_output=True, text=True, check=False, **kw)
    if r.returncode != 0:
        tail = (r.stderr or r.stdout or "").strip().splitlines()[-5:]
        raise MediaError(f"{Path(cmd[0]).name} exited {r.returncode}: " + " | ".join(tail))
    return r


@dataclass
class VideoInfo:
    width: int
    height: int
    fps: Fraction
    frames: int
    pix_fmt: str

    def to_json(self) -> dict:
        return {
            "width": self.width,
            "height": self.height,
            "fps": str(self.fps),
            "frames": self.frames,
            "pix_fmt": self.pix_fmt,
        }


def probe(path: Path) -> VideoInfo:
    """The first video stream; frames are counted from packets so a missing nb_frames does not matter"""
    r = _run(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-count_packets",
            "-show_entries",
            "stream=width,height,r_frame_rate,avg_frame_rate,nb_read_packets,pix_fmt",
            "-of",
            "json",
            str(path),
        ]
    )
    streams = json.loads(r.stdout).get("streams") or []
    if not streams:
        raise MediaError(f"no video stream in {path}")
    s = streams[0]
    rate = s.get("avg_frame_rate") or "0/0"
    if rate in ("0/0", "0/1"):
        rate = s.get("r_frame_rate") or "0/0"
    num, den = (int(x) for x in rate.split("/"))
    if num <= 0 or den <= 0:
        raise MediaError(f"unknown frame rate in {path}")
    frames = int(s.get("nb_read_packets") or 0)
    if frames <= 0:
        raise MediaError(f"no frames in {path}")
    return VideoInfo(int(s["width"]), int(s["height"]), Fraction(num, den), frames, s.get("pix_fmt") or "yuv420p")


def fast_key(path: Path) -> str:
    """Cheap identity for the queue: size plus the first and last 16 MiB"""
    h = hashlib.sha256()
    size = path.stat().st_size
    h.update(str(size).encode())
    with path.open("rb") as f:
        h.update(f.read(FAST_KEY_CHUNK))
        if size > FAST_KEY_CHUNK:
            f.seek(max(FAST_KEY_CHUNK, size - FAST_KEY_CHUNK))
            h.update(f.read(FAST_KEY_CHUNK))
    return h.hexdigest()


def stream_hash(path: Path) -> str:
    """sha256 of the first video stream's packets, independent of the container and the other tracks"""
    cmd = FFMPEG + ["-i", str(path), "-map", "0:v:0", "-c", "copy", "-f", "data", "-"]
    h = hashlib.sha256()
    n = 0
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
        for b in iter(lambda: p.stdout.read(1 << 20), b""):
            h.update(b)
            n += len(b)
        err = p.stderr.read().decode(errors="replace")
    if p.returncode != 0 or n == 0:
        raise MediaError(f"no stream hash for {path}: " + " | ".join(err.strip().splitlines()[-3:]))
    return h.hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def extract(src: Path, start: int, count: int, fps: Fraction, out: Path):
    """Frames [start, start + count) losslessly (FFV1); the seek lands half a frame early so rounding never skips one"""
    t = max(0.0, float((Fraction(start) - Fraction(1, 2)) / fps))
    _run(
        FFMPEG
        + [
            "-ss",
            f"{t:.6f}",
            "-i",
            str(src),
            "-map",
            "0:v:0",
            "-frames:v",
            str(count),
            "-an",
            "-sn",
            "-dn",
            "-fps_mode",
            "passthrough",
            "-c:v",
            "ffv1",
            "-level",
            "3",
            str(out),
        ]
    )


def count_frames(path: Path) -> int:
    return probe(path).frames


def encode_segment(src: Path, out: Path, fps: Fraction, skip: int, count: int, encoder: str):
    """Backend output -> cached segment: drops the context frames, stamps the source rate, encodes"""
    vf = f"trim=start_frame={skip}:end_frame={skip + count},setpts=N/({fps.numerator}/{fps.denominator})/TB"
    enc = ENCODERS.get(encoder)
    if enc is None:
        raise MediaError(f"unknown encoder {encoder}")
    _run(
        FFMPEG
        + [
            "-i",
            str(src),
            "-map",
            "0:v:0",
            "-vf",
            vf,
            "-r",
            f"{fps.numerator}/{fps.denominator}",
            "-an",
            "-sn",
            "-dn",
            *enc,
            str(out),
        ]
    )


ENCODERS = {
    "x264": ["-c:v", "libx264", "-preset", "medium", "-crf", "16", "-pix_fmt", "yuv420p"],
    "x265-10": [
        "-c:v",
        "libx265",
        "-preset",
        "medium",
        "-crf",
        "16",
        "-pix_fmt",
        "yuv420p10le",
        "-x265-params",
        "log-level=error",
    ],
    "nvenc-hevc-10": [
        "-c:v",
        "hevc_nvenc",
        "-preset",
        "p6",
        "-rc",
        "vbr",
        "-cq",
        "18",
        "-b:v",
        "0",
        "-pix_fmt",
        "p010le",
    ],
}


def concat(segments: list[Path], out: Path):
    """Stream-copies the segments into one file; they share codec and rate, so timestamps run on"""
    listing = out.with_suffix(".txt")
    listing.write_text("".join(f"file '{os.fspath(s.resolve())}'\n" for s in segments))
    try:
        _run(FFMPEG + ["-f", "concat", "-safe", "0", "-i", str(listing), "-map", "0:v:0", "-c", "copy", str(out)])
    finally:
        listing.unlink(missing_ok=True)
