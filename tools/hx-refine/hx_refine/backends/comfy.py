"""id46 backend worker: runs one segment frame by frame through a headless ComfyUI HTTP API on 127.0.0.1

    python -m hx_refine.backends.comfy run IN OUT --api URL --workflow GRAPH.json [--comfyui DIR --comfy_python PY]
    python -m hx_refine.backends.comfy stop

GRAPH.json is an API-format ComfyUI graph; the string "{{input_image}}" marks the LoadImage input, "{{restore_cond_pt}}"
the cached prompt conditioning, and every SaveImage node's images are collected. The ImageScale (reference) and
EmptyFlux2LatentImage (output) sizes are set per source: the reference must be a multiple of 32 on both axes with the
exact source aspect, or ID4.6 stretches the picture (s17 notes). The server is started on demand (nice 19, --listen 127.0.0.1) and left up
between segments; stop ends it so the runner can give the VRAM back when it pauses"""

import argparse
import json
import math
import os
import signal
import subprocess
import sys
import tempfile
import time
import urllib.parse
import urllib.request
import uuid
from pathlib import Path

from .. import paths

MARK = "{{input_image}}"
COND = "{{restore_cond_pt}}"
DEFAULT_WORKFLOW = Path(__file__).parent.parent / "workflows" / "id46_restore.json"


def ref_size(w: int, h: int, max_px=1_330_000) -> tuple[int, int]:
    """Largest reference with both sides multiples of 32 and the exact source aspect; 1280x720 -> 1536x864"""
    g = math.gcd(w, h)
    aw, ah = w // g, h // g
    step = math.lcm(32 // math.gcd(aw, 32), 32 // math.gcd(ah, 32))
    k = step * math.floor(math.sqrt(max_px / (aw * ah)) / step)
    if k > 0 and aw * k * ah * k >= 700_000:
        return aw * k, ah * k
    # no exact pair in range: the multiples of 32 near 1.2 MP with the smallest aspect error
    pairs = ((round(hh * w / h / 32) * 32, hh) for hh in range(512, 1248, 32))
    pairs = [(pw, ph) for pw, ph in pairs if 900_000 <= pw * ph <= max_px]
    return min(pairs, key=lambda p: abs(p[0] / p[1] - w / h))


def out_size(w: int, h: int, height: int) -> tuple[int, int]:
    """Output latent size: the target height, width by aspect, both multiples of 16"""
    return round(w * height / h / 16) * 16, round(height / 16) * 16


def prepare(graph: dict, w: int, h: int, height: int, cond: str) -> dict:
    rw, rh = ref_size(w, h)
    ow, oh = out_size(w, h, height)
    g = json.loads(json.dumps(graph))
    for node in g.values():
        ins = node.get("inputs", {})
        if node.get("class_type") == "ImageScale":
            ins["width"], ins["height"] = rw, rh
        elif node.get("class_type") == "EmptyFlux2LatentImage":
            ins["width"], ins["height"] = ow, oh
        for k, v in ins.items():
            if v == COND:
                ins[k] = cond
    return g


def _pidfile() -> Path:
    return paths.ensure(paths.runtime_dir()) / "comfyui.pid"


def _get(api: str, path: str, timeout=10) -> bytes:
    with urllib.request.urlopen(api + path, timeout=timeout) as r:
        return r.read()


def _post(api: str, path: str, body: bytes, ctype: str) -> dict:
    req = urllib.request.Request(api + path, data=body, headers={"Content-Type": ctype})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.loads(r.read() or b"{}")


def up(api: str) -> bool:
    try:
        _get(api, "/system_stats", timeout=3)
        return True
    except OSError:
        return False


def ensure_server(api: str, comfyui: str | None, python: str | None, wait_s=180):
    if up(api):
        return
    if not comfyui or not python:
        raise SystemExit(f"ComfyUI not reachable at {api} and no comfyui / comfy_python set to start it")
    port = urllib.parse.urlparse(api).port or 8188
    log_path = paths.ensure(paths.state_dir()) / "comfyui.log"
    with log_path.open("ab") as log:
        p = subprocess.Popen(
            [
                "nice",
                "-n",
                "19",
                python,
                "main.py",
                "--listen",
                "127.0.0.1",
                "--port",
                str(port),
                "--disable-auto-launch",
            ],
            cwd=comfyui,
            stdout=log,
            stderr=log,
            start_new_session=True,
        )
    _pidfile().write_text(str(p.pid))
    for _ in range(wait_s):
        if up(api):
            return
        if p.poll() is not None:
            raise SystemExit(f"ComfyUI exited {p.returncode}; see {log_path}")
        time.sleep(1)
    raise SystemExit("ComfyUI did not come up")


def stop():
    pf = _pidfile()
    try:
        pid = int(pf.read_text())
        os.killpg(pid, signal.SIGTERM)
    except (OSError, ValueError):
        pass
    pf.unlink(missing_ok=True)


def _upload(api: str, png: Path) -> str:
    b = uuid.uuid4().hex
    body = (
        (
            f'--{b}\r\nContent-Disposition: form-data; name="image"; filename="{png.name}"\r\n'
            f"Content-Type: image/png\r\n\r\n"
        ).encode()
        + png.read_bytes()
        + f'\r\n--{b}\r\nContent-Disposition: form-data; name="overwrite"\r\n\r\ntrue\r\n--{b}--\r\n'.encode()
    )
    return _post(api, "/upload/image", body, f"multipart/form-data; boundary={b}")["name"]


def _fill(node, name: str):
    if isinstance(node, dict):
        return {k: _fill(v, name) for k, v in node.items()}
    if isinstance(node, list):
        return [_fill(v, name) for v in node]
    return name if node == MARK else node


def render(api: str, graph: dict, png: Path, out: Path, timeout_s=900):
    name = _upload(api, png)
    pid = _post(api, "/prompt", json.dumps({"prompt": _fill(graph, name)}).encode(), "application/json")["prompt_id"]
    t0 = time.time()
    while time.time() - t0 < timeout_s:
        h = json.loads(_get(api, f"/history/{pid}")).get(pid)
        if h:
            status = h.get("status", {})
            if status.get("status_str") == "error":
                raise SystemExit(f"ComfyUI failed on {png.name}: {status.get('messages', [])[-1:]}")
            for node in h.get("outputs", {}).values():
                for img in node.get("images", []):
                    q = urllib.parse.urlencode({k: img.get(k, "") for k in ("filename", "subfolder", "type")})
                    out.write_bytes(_get(api, f"/view?{q}", timeout=60))
                    return
        time.sleep(0.5)
    raise SystemExit(f"ComfyUI timed out on {png.name}")


def _probe(src: str) -> tuple[int, int, str]:
    out = subprocess.check_output(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=width,height,r_frame_rate",
            "-of",
            "csv=p=0",
            src,
        ],
        text=True,
    ).strip()
    w, h, fps = out.split(",")[:3]
    return int(w), int(h), fps


def still(src: str, ts: str, out: Path, height: int, api: str, workflow: str, cond: str, comfyui=None, python=None):
    """One frame at ts (seconds or hh:mm:ss) through ID4.6 to a PNG; returns seconds spent in ComfyUI"""
    w, h, _ = _probe(src)
    graph = prepare(json.loads(Path(workflow or DEFAULT_WORKFLOW).read_text()), w, h, height, cond)
    ensure_server(api, comfyui, python)
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="hx-refine-still-", dir=out.parent) as d:
        png = Path(d, "frame.png")
        subprocess.run(
            ["ffmpeg", "-v", "error", "-nostdin", "-ss", str(ts), "-i", src, "-frames:v", "1", str(png)], check=True
        )
        t0 = time.time()
        render(api, graph, png, out)
        return time.time() - t0


def run(a):
    w, h, fps = _probe(a.src)
    graph = prepare(json.loads(Path(a.workflow or DEFAULT_WORKFLOW).read_text()), w, h, a.height, a.cond)
    ensure_server(a.api, a.comfyui, a.comfy_python)
    with tempfile.TemporaryDirectory(prefix="hx-refine-comfy-", dir=Path(a.dst).parent) as d:
        src_dir, out_dir = Path(d, "in"), Path(d, "out")
        src_dir.mkdir(), out_dir.mkdir()
        subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", a.src, str(src_dir / "%06d.png")], check=True)
        for png in sorted(src_dir.glob("*.png")):
            render(a.api, graph, png, out_dir / png.name)
        subprocess.run(
            [
                "ffmpeg",
                "-v",
                "error",
                "-nostdin",
                "-y",
                "-framerate",
                fps,
                "-i",
                str(out_dir / "%06d.png"),
                "-c:v",
                "ffv1",
                "-level",
                "3",
                a.dst,
            ],
            check=True,
        )


def main(argv=None):
    ap = argparse.ArgumentParser(prog="hx_refine.backends.comfy")
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("src")
    r.add_argument("dst")
    r.add_argument("--api", default="http://127.0.0.1:8717")
    r.add_argument("--workflow", default="")
    r.add_argument("--height", type=int, default=1440)
    r.add_argument("--cond", required=True, help="restore_cond.pt: the prompt encoded once (HXSaveCond)")
    r.add_argument("--comfyui")
    r.add_argument("--comfy_python")
    sub.add_parser("stop")
    a = ap.parse_args(argv)
    if a.cmd == "stop":
        stop()
    else:
        run(a)


if __name__ == "__main__":
    sys.exit(main())
