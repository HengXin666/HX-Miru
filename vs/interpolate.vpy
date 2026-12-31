# 补帧 for HX-MiteMite: mpv's vapoursynth filter runs this with video_in, container_fps and user_data, a JSON object
# from src/core/Interpolation.cpp: plugin (librife.so), model (an ncnn model directory), factor (output frames per
# source frame) and uhd (estimate the flow at half resolution). RIFE works on 32-bit float RGB, so the picture is
# converted there and back to the source's own format, and frames across a scene cut are repeated, not blended.
import json

import vapoursynth as vs

core = vs.core
params = json.loads(user_data)  # noqa: F821 (set by mpv)
clip = video_in  # noqa: F821
fps = container_fps if container_fps and container_fps > 0 else 24000 / 1001  # noqa: F821

if not hasattr(core, "rife"):
    core.std.LoadPlugin(params["plugin"])

# mpv's input node has no frame rate; RIFE needs one to set the output's frame durations
clip = core.std.AssumeFPS(clip, fpsnum=round(fps * 1000), fpsden=1000)
source_format = clip.format
matrix = "709" if clip.height >= 720 else "170m"

rgb = core.resize.Bicubic(clip, format=vs.RGBS, matrix_in_s=matrix)

# Scene cuts: the mean difference to the next frame on a small grey copy, as _SceneChangeNext for RIFE's sc mode
small = core.resize.Bilinear(clip, 160, 90, format=vs.GRAYS, matrix_in_s=matrix)
# (mpv's clip is endless, so the shifted copy never runs out)
stats = core.std.PlaneStats(small, small[1:])


def mark_cut(n, f):
    out = f[0].copy()
    out.props["_SceneChangeNext"] = 1 if f[1].props["PlaneStatsDiff"] > 0.12 else 0
    return out


rgb = core.std.ModifyFrame(rgb, clips=[rgb, stats], selector=mark_cut)
rgb = core.rife.RIFE(rgb, model_path=params["model"], factor_num=int(params["factor"]), factor_den=1,
                     sc=True, uhd=bool(params.get("uhd", False)))

core.resize.Bicubic(rgb, format=source_format.id, matrix_s=matrix).set_output()
