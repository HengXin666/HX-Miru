"""Runtime envs a backend needs beyond hx-refine itself, installed with uv from pinned wheels (no source builds)

rife: the player's RIFE (librife.so, ncnn Vulkan, and its models) copied out of the installed HX-MiteMite AppImage
into $XDG_DATA_HOME/hx-refine/rife; runs under the system python's vapoursynth.
gpu: torch + nvidia-vfx (RTX VSR) + TensorRT, for vsr and span, in $XDG_DATA_HOME/hx-refine/gpu-venv. uv hardlinks
from its cache, so a machine that already has these wheels spends no extra disk"""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from . import paths

PY = "3.12"
INDEXES = ["--extra-index-url", "https://pypi.nvidia.com"]
ENVS = {
    "gpu": [
        "torch==2.16.0",
        "numpy==2.6.0",
        "nvidia-vfx==0.2.1.0",
        "tensorrt-cu13-libs==11.5.0.63",
        "tensorrt-cu13-bindings==11.5.0.63",
    ],
}


class EnvError(RuntimeError):
    pass


def venv(name: str):
    return paths.data_dir() / f"{name}-venv"


def rife_dir() -> Path:
    return paths.data_dir() / "rife"


def appimage() -> Path:
    apps = Path(os.environ.get("APPS_DIR") or Path.home() / "Apps")
    return apps / "HX-MiteMite.AppImage"


def install_rife(log=print) -> Path:
    img = appimage()
    if not img.is_file():
        raise EnvError(f"rife: {img} not found; install HX-MiteMite first (packaging/update.sh)")
    dest = rife_dir()
    with tempfile.TemporaryDirectory(dir=paths.ensure(paths.data_dir())) as d:
        for pat in ("usr/lib/vapoursynth/librife.so", "usr/share/hx-mitemite/vs/models/*"):
            r = subprocess.run([str(img), "--appimage-extract", pat], cwd=d, capture_output=True, check=False)
            if r.returncode != 0:
                raise EnvError(f"rife: extracting {pat} from {img} failed")
        root = Path(d) / "squashfs-root" / "usr"
        shutil.rmtree(dest, ignore_errors=True)
        dest.mkdir(parents=True)
        shutil.move(str(root / "lib/vapoursynth/librife.so"), dest / "librife.so")
        shutil.move(str(root / "share/hx-mitemite/vs/models"), dest / "models")
    log(f"rife: {dest}")
    return dest


def install(name: str, log=print):
    if name == "rife":
        return install_rife(log)
    reqs = ENVS.get(name)
    if reqs is None:
        raise EnvError(f"unknown env {name}; known: {', '.join(ENVS)}")
    uv = shutil.which("uv")
    if not uv:
        raise EnvError("uv is needed: https://docs.astral.sh/uv/")
    d = venv(name)
    paths.ensure(d.parent)
    for cmd in (
        [uv, "venv", "--python", PY, str(d)],
        [uv, "pip", "install", "--python", str(d / "bin" / "python"), "--only-binary", ":all:", *INDEXES, *reqs],
    ):
        log(" ".join(cmd))
        if subprocess.run(cmd, check=False).returncode != 0:
            raise EnvError(f"{name}: {cmd[1]} failed")
    return d
