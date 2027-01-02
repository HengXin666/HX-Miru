"""Where hx-refine keeps its queue, models, cache and runtime files (XDG)"""

import os
from pathlib import Path

APP = "hx-refine"


def _xdg(var: str, default: str) -> Path:
    v = os.environ.get(var)
    return Path(v) if v else Path.home() / default


def data_dir() -> Path:
    return _xdg("XDG_DATA_HOME", ".local/share") / APP


def cache_dir() -> Path:
    return _xdg("XDG_CACHE_HOME", ".cache") / APP


def config_dir() -> Path:
    return _xdg("XDG_CONFIG_HOME", ".config") / APP


def state_dir() -> Path:
    return _xdg("XDG_STATE_HOME", ".local/state") / APP


def runtime_dir() -> Path:
    """Lock and the player's heartbeat; the state dir when there is no XDG_RUNTIME_DIR"""
    v = os.environ.get("XDG_RUNTIME_DIR")
    return Path(v) / APP if v else state_dir() / "run"


def queue_db() -> Path:
    return data_dir() / "queue.db"


def models_dir() -> Path:
    return data_dir() / "models"


def jobs_dir() -> Path:
    return cache_dir() / "jobs"


def ensure(p: Path) -> Path:
    p.mkdir(parents=True, exist_ok=True, mode=0o700)
    return p
