"""manifest.json beside the segments: which segment covers which frames and its sha256, written atomically"""

import json
import os
from pathlib import Path

from .media import sha256_file

NAME = "manifest.json"


def seg_name(i: int) -> str:
    return f"seg_{i:05d}.mkv"


class Manifest:
    def __init__(self, directory: Path, data: dict):
        self.dir = directory
        self.data = data

    @classmethod
    def open(cls, directory: Path, header: dict) -> "Manifest":
        """Loads the manifest if its header matches this job, else starts an empty one"""
        p = directory / NAME
        if p.exists():
            try:
                data = json.loads(p.read_text())
                if data.get("header") == header:
                    return cls(directory, data)
            except (OSError, ValueError):
                pass
        return cls(directory, {"header": header, "segments": {}, "final": None})

    def save(self):
        p = self.dir / NAME
        tmp = p.with_suffix(".tmp")
        with tmp.open("w") as f:
            json.dump(self.data, f, indent=1, sort_keys=True)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, p)

    def verified(self, i: int) -> bool:
        """The segment is listed, its file exists and its sha256 still matches"""
        e = self.data["segments"].get(str(i))
        if not e:
            return False
        f = self.dir / e["file"]
        return f.is_file() and sha256_file(f) == e["sha256"]

    def record(self, i: int, start: int, count: int, path: Path, frames_out: int | None = None):
        self.data["segments"][str(i)] = {
            "file": path.name,
            "start": start,
            "count": count,
            "frames_out": count if frames_out is None else frames_out,
            "sha256": sha256_file(path),
        }
        self.save()

    def set_final(self, path: Path | None):
        self.data["final"] = {"file": path.name, "sha256": sha256_file(path)} if path else None
        self.save()

    def final_ok(self) -> Path | None:
        e = self.data.get("final")
        if not e:
            return None
        f = self.dir / e["file"]
        return f if f.is_file() and sha256_file(f) == e["sha256"] else None
