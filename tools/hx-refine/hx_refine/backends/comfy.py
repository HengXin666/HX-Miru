"""id46 backend worker: runs one segment frame by frame through a headless ComfyUI HTTP API on 127.0.0.1

    python -m hx_refine.backends.comfy run IN OUT --api URL --workflow GRAPH.json [--comfyui DIR --comfy_python PY]
    python -m hx_refine.backends.comfy stop

GRAPH.json is an API-format ComfyUI graph; the string "{{input_image}}" marks the LoadImage input and every
SaveImage node's images are collected. The server is started on demand (nice 19, --listen 127.0.0.1) and left up
between segments; stop ends it so the runner can give the VRAM back when it pauses"""

import argparse
import json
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


def run(a):
    graph = json.loads(Path(a.workflow).read_text())
    ensure_server(a.api, a.comfyui, a.comfy_python)
    fps = subprocess.check_output(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=r_frame_rate",
            "-of",
            "csv=p=0",
            a.src,
        ],
        text=True,
    ).strip()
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
    r.add_argument("--workflow", required=True)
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
