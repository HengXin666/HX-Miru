from hx_refine import backends, paths, runner
from hx_refine.jobqueue import JobQueue


def test_enqueue_is_idempotent_and_requeues_failed():
    q = JobQueue(paths.queue_db())
    a = q.enqueue("/v/a.mp4", "k1", "reference", {"height": "720"})
    b = q.enqueue("/v/a.mp4", "k1", "reference", {"height": "720"})
    assert a.id == b.id and b.state == "queued"
    q.update(a.id, state="failed", message="boom")
    c = q.enqueue("/v/a.mp4", "k1", "reference", {"height": "720"})
    assert c.state == "queued" and c.message is None
    q.update(a.id, state="done")
    assert q.enqueue("/v/a.mp4", "k1", "reference", {"height": "720"}).state == "done"
    assert q.enqueue("/v/a.mp4", "k1", "reference", {"height": "1080"}).id != a.id


def test_recover_requeues_running():
    q = JobQueue(paths.queue_db())
    j = q.enqueue("/v/a.mp4", "k", "reference", {})
    q.update(j.id, state="running")
    assert q.recover() == 1
    assert q.get(j.id).state == "queued"


def test_queue_survives_reopen():
    q = JobQueue(paths.queue_db())
    j = q.enqueue("/v/a.mp4", "k", "reference", {})
    q.close()
    assert JobQueue(paths.queue_db()).get(j.id).source == "/v/a.mp4"


def test_cache_key_parts(monkeypatch):
    b = backends.get("reference")
    k = runner.cache_key("s1", b, {"height": "720"})
    assert k == runner.cache_key("s1", b, {"height": "720"})
    assert k != runner.cache_key("s2", b, {"height": "720"})
    assert k != runner.cache_key("s1", b, {"height": "1080"})
    assert k != runner.cache_key("s1", b, {"height": "720", "segment_frames": "10"})
    monkeypatch.setattr(runner, "PIPELINE_VERSION", 999)
    assert k != runner.cache_key("s1", b, {"height": "720"})


def test_file_setting_keys_by_content(tmp_path):
    b = backends.Backend("x", ["true", "{in}", "{out}", "{workflow}"], key_params=("workflow",))
    w = tmp_path / "w.json"
    w.write_text("{}")
    k1 = b.identity({"workflow": str(w)})
    w.write_text('{"a": 1}')
    assert b.identity({"workflow": str(w)}) != k1


def test_stream_hash_ignores_container_and_audio(clip, tmp_path):
    from hx_refine import media

    mkv = tmp_path / "same.mkv"
    import subprocess

    subprocess.run(
        ["ffmpeg", "-v", "error", "-nostdin", "-i", str(clip), "-map", "0:v", "-c", "copy", str(mkv)], check=True
    )
    assert media.stream_hash(clip) == media.stream_hash(mkv)
    assert len(media.stream_hash(clip)) == 64
