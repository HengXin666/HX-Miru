"""Persistent job queue in SQLite (WAL): survives restarts, one row per (source, backend, params)"""

import json
import sqlite3
import time
from dataclasses import dataclass
from pathlib import Path

SCHEMA = """
CREATE TABLE IF NOT EXISTS jobs (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    source TEXT NOT NULL,
    source_key TEXT NOT NULL,
    backend TEXT NOT NULL,
    params TEXT NOT NULL,
    state TEXT NOT NULL DEFAULT 'queued',
    cache_key TEXT,
    segments_done INTEGER NOT NULL DEFAULT 0,
    segments_total INTEGER NOT NULL DEFAULT 0,
    final_path TEXT,
    message TEXT,
    created REAL NOT NULL,
    updated REAL NOT NULL,
    UNIQUE (source_key, backend, params)
);
CREATE INDEX IF NOT EXISTS jobs_state ON jobs (state, id);
CREATE INDEX IF NOT EXISTS jobs_source ON jobs (source);
"""

# queued -> running -> done | failed; running -> paused -> running; any -> cancelled
STATES = ("queued", "running", "paused", "done", "failed", "cancelled")


@dataclass
class Job:
    id: int
    source: str
    source_key: str
    backend: str
    params: dict
    state: str
    cache_key: str | None
    segments_done: int
    segments_total: int
    final_path: str | None
    message: str | None
    created: float
    updated: float

    @property
    def progress(self) -> float:
        if self.state == "done":
            return 1.0
        return self.segments_done / self.segments_total if self.segments_total else 0.0

    def to_json(self) -> dict:
        d = dict(self.__dict__)
        d["progress"] = round(self.progress, 4)
        return d


def canonical(params: dict) -> str:
    return json.dumps(params, sort_keys=True, separators=(",", ":"))


class JobQueue:
    def __init__(self, path: Path):
        path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(path), timeout=30, isolation_level=None)
        self.db.row_factory = sqlite3.Row
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA busy_timeout=30000")
        self.db.executescript(SCHEMA)

    def close(self):
        self.db.close()

    def _job(self, row) -> Job | None:
        if row is None:
            return None
        d = dict(row)
        d["params"] = json.loads(d["params"])
        return Job(**d)

    def enqueue(self, source: str, source_key: str, backend: str, params: dict) -> Job:
        """Adds a job, or requeues the existing one for the same source and settings unless it is done or running"""
        now = time.time()
        p = canonical(params)
        self.db.execute(
            "INSERT INTO jobs (source, source_key, backend, params, created, updated) VALUES (?,?,?,?,?,?) "
            "ON CONFLICT (source_key, backend, params) DO UPDATE SET source=excluded.source, updated=excluded.updated, "
            "state=CASE WHEN state IN ('done','running') THEN state ELSE 'queued' END, "
            "message=CASE WHEN state IN ('done','running') THEN message ELSE NULL END",
            (source, source_key, backend, p, now, now),
        )
        row = self.db.execute(
            "SELECT * FROM jobs WHERE source_key=? AND backend=? AND params=?", (source_key, backend, p)
        ).fetchone()
        return self._job(row)

    def get(self, job_id: int) -> Job | None:
        return self._job(self.db.execute("SELECT * FROM jobs WHERE id=?", (job_id,)).fetchone())

    def for_source(self, source: str) -> Job | None:
        """The newest job for a file path"""
        return self._job(
            self.db.execute(
                "SELECT * FROM jobs WHERE source=? ORDER BY updated DESC, id DESC LIMIT 1", (source,)
            ).fetchone()
        )

    def all(self) -> list[Job]:
        return [self._job(r) for r in self.db.execute("SELECT * FROM jobs ORDER BY id")]

    def next_runnable(self) -> Job | None:
        return self._job(
            self.db.execute("SELECT * FROM jobs WHERE state IN ('queued','paused') ORDER BY id LIMIT 1").fetchone()
        )

    def update(self, job_id: int, **fields):
        for k in fields:
            if k not in ("state", "cache_key", "segments_done", "segments_total", "final_path", "message"):
                raise KeyError(k)
        if "state" in fields and fields["state"] not in STATES:
            raise ValueError(fields["state"])
        fields["updated"] = time.time()
        cols = ", ".join(f"{k}=?" for k in fields)
        self.db.execute(f"UPDATE jobs SET {cols} WHERE id=?", (*fields.values(), job_id))

    def recover(self) -> int:
        """Jobs left 'running' by a runner that died; only called while holding the runner lock"""
        return self.db.execute("UPDATE jobs SET state='queued' WHERE state='running'").rowcount
