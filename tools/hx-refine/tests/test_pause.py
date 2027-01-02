import os
import stat
import time

from hx_refine import pause


def test_heartbeat(xdg):
    assert not pause.player_playing()
    hb = pause.heartbeat_path()
    hb.parent.mkdir(parents=True)
    hb.touch()
    assert pause.player_playing()
    old = time.time() - 60
    os.utime(hb, (old, old))
    assert not pause.player_playing()


def _supply(root, name, kind, online=None):
    d = root / name
    d.mkdir(parents=True)
    (d / "type").write_text(kind + "\n")
    if online is not None:
        (d / "online").write_text(online + "\n")


def test_battery(tmp_path):
    root = tmp_path / "ps"
    _supply(root, "BAT0", "Battery")
    _supply(root, "AC", "Mains", "0")
    assert pause.on_battery(root)
    (root / "AC" / "online").write_text("1\n")
    assert not pause.on_battery(root)
    desktop = tmp_path / "desk"
    _supply(desktop, "AC", "Mains", "0")
    assert not pause.on_battery(desktop)
    assert not pause.on_battery(tmp_path / "missing")


def test_gpu_hot(tmp_path, monkeypatch):
    smi = tmp_path / "nvidia-smi"
    smi.write_text('#!/bin/sh\necho "$HX_T, $HX_S"\n')
    smi.chmod(smi.stat().st_mode | stat.S_IEXEC)
    monkeypatch.setenv("PATH", f"{tmp_path}:{os.environ['PATH']}")
    monkeypatch.setenv("HX_T", "70")
    monkeypatch.setenv("HX_S", "Not Active")
    assert not pause.gpu_hot()
    monkeypatch.setenv("HX_T", "88")
    assert pause.gpu_hot()
    monkeypatch.setenv("HX_T", "70")
    monkeypatch.setenv("HX_S", "Active")
    assert pause.gpu_hot()
    assert not pause.gpu_hot("no-such-smi")


def test_reason_order(xdg, monkeypatch):
    monkeypatch.setattr(pause, "on_battery", lambda: False)
    monkeypatch.setattr(pause, "gpu_hot", lambda: True)
    assert pause.reason(False) is None
    assert pause.reason(True) == "gpu-hot"
    hb = pause.heartbeat_path()
    hb.parent.mkdir(parents=True)
    hb.touch()
    assert pause.reason(True) == "player-playing"
