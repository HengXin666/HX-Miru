import json
import os
import subprocess

import pytest

from hx_refine import cli, media, models, paths, runner
from hx_refine.jobqueue import JobQueue

PARAMS = {"height": "360", "segment_frames": "20"}


def _job(q, clip, backend="reference", params=PARAMS):
    return q.enqueue(str(clip), media.fast_key(clip), backend, params)


def test_reference_end_to_end(clip):
    q = JobQueue(paths.queue_db())
    job = _job(q, clip)
    final = runner.run_job(q, job, lambda gpu: None)
    info = media.probe(final)
    assert (info.width, info.height, info.frames) == (640, 360, 50)
    assert info.fps == media.probe(clip).fps
    j = q.get(job.id)
    assert (j.state, j.segments_done, j.segments_total, j.progress) == ("done", 3, 3, 1.0)
    man = json.loads((paths.jobs_dir() / j.cache_key / "manifest.json").read_text())
    assert sorted(man["segments"]) == ["0", "1", "2"]
    assert [man["segments"][k]["count"] for k in "012"] == [20, 20, 10]
    assert not (paths.jobs_dir() / j.cache_key / "work").exists()


def test_pause_then_resume_skips_done_segments(clip, capsys):
    q = JobQueue(paths.queue_db())
    job = _job(q, clip)
    calls = []

    def pause_after_first(gpu):
        calls.append(gpu)
        return "player-playing" if len(calls) > 1 else None

    with pytest.raises(runner.Paused):
        runner.run_job(q, job, pause_after_first)
    d = paths.jobs_dir() / q.get(job.id).cache_key
    seg0 = d / "seg_00000.mkv"
    mtime = seg0.stat().st_mtime_ns
    assert not (d / "seg_00001.mkv").exists()
    capsys.readouterr()
    runner.run_job(q, q.get(job.id), lambda gpu: None)
    out = capsys.readouterr().out
    assert "skip segment 0 (sha256 ok)" in out and "segment 1 done" in out
    assert seg0.stat().st_mtime_ns == mtime


def test_corrupt_segment_is_redone(clip, capsys):
    q = JobQueue(paths.queue_db())
    job = _job(q, clip)
    runner.run_job(q, job, lambda gpu: None)
    d = paths.jobs_dir() / q.get(job.id).cache_key
    (d / "final.mkv").unlink()
    with (d / "seg_00001.mkv").open("ab") as f:
        f.write(b"x")
    capsys.readouterr()
    runner.run_job(q, q.get(job.id), lambda gpu: None)
    out = capsys.readouterr().out
    assert "skip segment 0" in out and "segment 1 done" in out and "skip segment 2" in out
    assert media.probe(d / "final.mkv").frames == 50


def test_frames_line_up_with_context_and_odd_segments(clip, tmp_path):
    """Every output frame, scaled back, matches the source frame at the same index"""
    q = JobQueue(paths.queue_db())
    job = _job(q, clip, params={"height": "360", "segment_frames": "7", "context": "2"})
    final = runner.run_job(q, job, lambda gpu: None)
    stats = tmp_path / "psnr.txt"
    subprocess.run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-nostdin",
            "-i",
            final,
            "-i",
            str(clip),
            "-lavfi",
            f"[0:v]scale=320:180:flags=area[a];[a][1:v]psnr=stats_file={stats}",
            "-f",
            "null",
            "-",
        ],
        check=True,
    )
    psnr = [float(ln.split("psnr_avg:")[1].split()[0]) for ln in stats.read_text().splitlines()]
    assert len(psnr) == 50 and min(psnr) > 30


def test_run_pause_exit_code_and_status(clip, monkeypatch):
    q = JobQueue(paths.queue_db())
    job = _job(q, clip)
    monkeypatch.setattr(runner.pause, "reason", lambda gpu: "on-battery")
    assert runner.run(q) == runner.EX_PAUSED
    st = runner.status(q, str(clip))
    assert (st["state"], st["message"]) == ("paused", "on-battery")
    monkeypatch.setattr(runner.pause, "reason", lambda gpu: None)
    assert runner.run(q) == 0
    st = runner.status(q, str(clip))
    assert st["state"] == "done" and os.path.isfile(st["final_path"])
    os.unlink(st["final_path"])
    assert runner.status(q, str(clip))["state"] == "failed"
    assert q.get(job.id).id == job.id


def test_unavailable_backend_fails_the_job_only(clip):
    q = JobQueue(paths.queue_db())
    job = _job(q, clip, backend="seedvr2", params={})
    assert runner.run(q, ignore_pause=True) == 0
    j = q.get(job.id)
    assert j.state == "failed" and "not installed" in j.message


def test_status_none(clip):
    assert runner.status(JobQueue(paths.queue_db()), str(clip)) == {"state": "none"}


def test_cli_enqueue_run_status(clip, capsys):
    assert cli.main(["enqueue", str(clip), "--param", "height=360", "--param", "segment_frames=25", "--json"]) == 0
    j = json.loads(capsys.readouterr().out)
    assert j["state"] == "queued"
    assert cli.main(["run", "--ignore-pause"]) == 0
    capsys.readouterr()
    assert cli.main(["status", str(clip), "--json"]) == 0
    st = json.loads(capsys.readouterr().out)
    assert st["state"] == "done" and st["progress"] == 1.0


def test_install_checks_sha256(tmp_path, monkeypatch):
    blob = tmp_path / "w.bin"
    blob.write_bytes(b"weights")
    good = media.sha256_file(blob)
    entry = {"path": "w.bin", "size": 7, "url": blob.as_uri(), "sha256": "0" * 64}
    monkeypatch.setattr(models, "manifest", lambda: {"m": {"about": "", "files": [entry]}})
    with pytest.raises(models.ModelError, match="does not match"):
        models.install("m", log=lambda s: None)
    assert not any(models.model_dir("m").iterdir())
    entry["sha256"] = good
    models.install("m", log=lambda s: None)
    assert models.installed("m")


def test_shipped_manifest_is_well_formed():
    for m in models.manifest().values():
        for f in m["files"]:
            assert len(f["sha256"]) == 64 and f["url"].startswith("https://") and f["size"] > 0
