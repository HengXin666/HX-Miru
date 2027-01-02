# 真人高档 for HX-MiteMite: mpv's vapoursynth filter runs this with video_in and user_data, a JSON object from
# src/core/LiveSr.cpp: plugin (vs-mlrt's libvstrt.so) and engine (a TensorRT engine of 2xLiveActionV1_SPAN built
# for exactly this input size, fp16 in and out). The picture goes to 16-bit float RGB, through the engine at twice
# the size, and back to the source's own format. Frame durations ride on the frames (_DurationNum/_DurationDen), so
# this can follow the RIFE filter in the chain
import json

import vapoursynth as vs

core = vs.core
params = json.loads(user_data)  # noqa: F821 (set by mpv)
clip = video_in  # noqa: F821

if not hasattr(core, "trt"):
    core.std.LoadPlugin(params["plugin"])

source_format = clip.format
matrix = "709" if clip.height >= 720 else "170m"

rgb = core.resize.Bicubic(clip, format=vs.RGBH, matrix_in_s=matrix)
# two CUDA streams overlap one frame's copies with the next frame's inference; the graph saves launch overhead
up = core.trt.Model(rgb, engine_path=params["engine"], num_streams=2, use_cuda_graph=True)
core.resize.Bicubic(up, format=source_format.id, matrix_s=matrix, dither_type="none").set_output()
