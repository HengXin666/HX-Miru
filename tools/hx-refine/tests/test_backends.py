import json

from hx_refine import backends, cli
from hx_refine.backends import vsr


def test_backends_json_lists_every_backend(capsys):
    assert cli.main(["backends", "--json"]) == 0
    rows = {r["name"]: r for r in json.loads(capsys.readouterr().out)}
    assert {"reference", "vsr", "id46", "seedvr2"} <= set(rows)
    assert rows["reference"]["installed"] is True
    v = rows["vsr"]
    assert v["kind"] == "video" and "1440" in v["targets"] and v["gpu"] is True
    # no GPU venv in the test HOME
    assert v["installed"] is False and "hx-refine install vsr" in v["message"]


def test_vsr_unavailable_without_env():
    b = backends.get("vsr")
    try:
        b.check({})
    except backends.BackendUnavailable as e:
        assert "gpu-venv" in str(e)
    else:
        raise AssertionError("vsr should need its env")


def test_vsr_quality_names_map_to_sdk_levels():
    assert vsr.quality_id("high") == 3
    assert vsr.quality_id("ultra") == 4
    assert vsr.quality_id("deblur-low") == 12
    assert vsr.quality_id("denoise-ultra") == 11
    assert vsr.quality_id("highbitrate-medium") == 17
    assert vsr.quality_id("streaming-ultra") == 23


def test_vsr_out_size_keeps_aspect_even():
    assert vsr.out_size(1280, 720, 1440, 0) == (2560, 1440)
    assert vsr.out_size(1920, 1080, 1440, 0) == (2560, 1440)
    assert vsr.out_size(1280, 720, 1080, 0) == (1920, 1080)
    assert vsr.out_size(1440, 1080, 1440, 0) == (1920, 1440)


def test_vsr_color_matches_bt709_limited():
    import pytest

    torch = pytest.importorskip("torch")
    rgb = torch.zeros(3, 2, 2)
    rgb[:] = torch.tensor([1.0, 1.0, 1.0])[:, None, None]
    out = vsr.rgb_to_yuv420p10(rgb, torch)
    assert out[:4].tolist() == [940] * 4 and out[4:].tolist() == [512, 512]


def test_fps_post_step_doubles_frames(clip):
    """A stand-in for rife60 (ffmpeg repeats each frame); the runner trims context and lands whole output segments"""
    from hx_refine import media, paths, runner
    from hx_refine.jobqueue import JobQueue

    fake = ["ffmpeg", "-v", "error", "-nostdin", "-y", "-i", "{in}", "-vf", "fps=fps=source_fps*{num}/{den}:round=near"]
    cfg = {"rife60": {"argv": fake + ["-c:v", "ffv1", "{out}"], "defaults": {"num": "2", "den": "1"}}}
    (paths.config_dir()).mkdir(parents=True, exist_ok=True)
    (paths.config_dir() / "backends.json").write_text(json.dumps(cfg))
    q = JobQueue(paths.queue_db())
    job = q.enqueue(
        str(clip), media.fast_key(clip), "reference", {"height": "180", "segment_frames": "20", "fps": "50"}
    )
    final = runner.run_job(q, job, lambda gpu: None)
    info = media.probe(final)
    assert info.frames == 100 and info.fps == 50


def test_rate_ratio():
    from fractions import Fraction

    from hx_refine import runner

    assert runner.rate_ratio("", Fraction(25)) == 1
    assert runner.rate_ratio("60", Fraction(30000, 1001)) == 2
    assert runner.rate_ratio("60", Fraction(25)) == Fraction(12, 5)
    assert runner.rate_ratio("60", Fraction(60)) == 1
    assert runner.align(300, Fraction(12, 5)) == 300 and runner.align(7, Fraction(12, 5)) == 10


def test_id46_reference_and_output_sizes():
    from hx_refine.backends import comfy

    assert comfy.ref_size(1280, 720) == (1536, 864)
    assert comfy.ref_size(1920, 1080) == (1536, 864)
    assert comfy.ref_size(1440, 1080) == (1280, 960)
    rw, rh = comfy.ref_size(1920, 804)
    assert rw % 32 == 0 and rh % 32 == 0 and abs(rw / rh - 1920 / 804) < 0.01
    assert comfy.out_size(1280, 720, 1440) == (2560, 1440)


def test_id46_graph_gets_sizes_and_cond():
    from hx_refine.backends import comfy

    g = comfy.prepare(json.loads(comfy.DEFAULT_WORKFLOW.read_text()), 1920, 1080, 1080, "/c/restore_cond.pt")
    by = {n["class_type"]: n["inputs"] for n in g.values()}
    assert (by["ImageScale"]["width"], by["ImageScale"]["height"]) == (1536, 864)
    assert (by["EmptyFlux2LatentImage"]["width"], by["EmptyFlux2LatentImage"]["height"]) == (1920, 1088)
    assert by["HXLoadCond"]["path"] == "/c/restore_cond.pt"
    assert by["LoadImage"]["image"] == comfy.MARK
