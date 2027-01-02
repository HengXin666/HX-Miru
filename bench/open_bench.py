"""打开视频到第一帧: libmpv 渲染 API 画进一个不可见的 EGL 上下文 (NVIDIA 的 EGL device, 不开窗口, 不出声).

在解开的 AppImage 里跑, 用它的 libmpv 和着色器, 和播放器同样的选项 (hwdec=auto-safe, keep-open, idle):

    R=/tmp/x/squashfs-root/usr
    LD_LIBRARY_PATH=$R/lib timeout 10 nice -n 19 python3 bench/open_bench.py --usr $R --file a.mkv --enhance anime

--apply 选着色器什么时候设:
  late   播放器 (修复前) 的做法: 等 video-out-params 有了片源尺寸再同步设 glsl-shaders
  async  同 late, 但用 mpv_set_property_async, 设的线程不等 mpv
  early  loadfile 之前就设好
  after  先画出第一帧原画, 再设 glsl-shaders
--gl-cache DIR 把 NVIDIA 驱动的着色器磁盘缓存指到 DIR (空目录 = 冷), --mpv-cache DIR 设 mpv 的 gpu-shader-cache-dir.
打印一行 JSON: 从 loadfile 起各阶段的毫秒数, 以及前几次 render 调用各自的耗时 (render 后 glFinish, 含着色器编译).
"""

import argparse
import ctypes as C
import json
import os
import sys
import time

CHAINS = {
    # src/core/VideoEnhance.cpp 的 Anime4K A (标准) 与真人链
    "anime": ["Anime4K_Clamp_Highlights.glsl", "Anime4K_Restore_CNN_M.glsl", "Anime4K_Upscale_CNN_x2_M.glsl",
              "Anime4K_AutoDownscalePre_x2.glsl", "Anime4K_AutoDownscalePre_x4.glsl", "Anime4K_Upscale_CNN_x2_S.glsl"],
    "live": ["ArtCNN_C4F16_DS.glsl", "KrigBilateral.glsl"],
}

# mpv/client.h, mpv/render.h, mpv/render_gl.h
MPV_FORMAT_STRING, MPV_FORMAT_INT64, MPV_FORMAT_DOUBLE = 1, 4, 5
EV_START_FILE, EV_END_FILE, EV_FILE_LOADED, EV_PROPERTY_CHANGE, EV_PLAYBACK_RESTART = 6, 7, 8, 22, 21
RP_API_TYPE, RP_GL_INIT, RP_GL_FBO, RP_FLIP_Y = 1, 2, 3, 4
UPDATE_FRAME = 1

# EGL
EGL_PLATFORM_DEVICE_EXT = 0x313F
EGL_NONE, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT = 0x3038, 0x3033, 0x0001
EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_OPENGL_API = 0x3040, 0x0008, 0x30A2
GL_FRAMEBUFFER, GL_TEXTURE_2D, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE = 0x8D40, 0x0DE1, 0x8058, 0x1908, 0x1401
GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_COMPLETE = 0x8CE0, 0x8CD5


class MpvEvent(C.Structure):
    _fields_ = [("event_id", C.c_int), ("error", C.c_int), ("reply_userdata", C.c_uint64), ("data", C.c_void_p)]


class MpvEventProperty(C.Structure):
    _fields_ = [("name", C.c_char_p), ("format", C.c_int), ("data", C.c_void_p)]


class MpvRenderParam(C.Structure):
    _fields_ = [("type", C.c_int), ("data", C.c_void_p)]


GETPROC = C.CFUNCTYPE(C.c_void_p, C.c_void_p, C.c_char_p)


class GlInit(C.Structure):
    _fields_ = [("get_proc_address", GETPROC), ("ctx", C.c_void_p)]


class GlFbo(C.Structure):
    _fields_ = [("fbo", C.c_int), ("w", C.c_int), ("h", C.c_int), ("internal_format", C.c_int)]


def egl_context():
    egl = C.CDLL("libEGL.so.1")
    egl.eglGetProcAddress.restype = C.c_void_p
    egl.eglGetProcAddress.argtypes = [C.c_char_p]

    def proc(name, res, *args):
        return C.CFUNCTYPE(res, *args)(egl.eglGetProcAddress(name))

    query = proc(b"eglQueryDevicesEXT", C.c_uint, C.c_int, C.POINTER(C.c_void_p), C.POINTER(C.c_int))
    platform = proc(b"eglGetPlatformDisplayEXT", C.c_void_p, C.c_uint, C.c_void_p, C.POINTER(C.c_int))
    devs = (C.c_void_p * 8)()
    n = C.c_int()
    if not query(8, devs, C.byref(n)) or n.value == 0:
        sys.exit("no EGL device")
    egl.eglInitialize.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p]
    egl.eglChooseConfig.argtypes = [C.c_void_p, C.POINTER(C.c_int), C.POINTER(C.c_void_p), C.c_int, C.POINTER(C.c_int)]
    egl.eglCreateContext.restype = C.c_void_p
    egl.eglCreateContext.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.POINTER(C.c_int)]
    egl.eglMakeCurrent.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.c_void_p]
    for i in range(n.value):  # the first device that gives a GL context (the NVIDIA GPU)
        dpy = platform(EGL_PLATFORM_DEVICE_EXT, devs[i], None)
        if not dpy or not egl.eglInitialize(dpy, None, None):
            continue
        egl.eglBindAPI(EGL_OPENGL_API)
        attrs = (C.c_int * 5)(EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE)
        cfg = C.c_void_p()
        nc = C.c_int()
        if not egl.eglChooseConfig(dpy, attrs, C.byref(cfg), 1, C.byref(nc)) or nc.value == 0:
            continue
        ctx = egl.eglCreateContext(dpy, cfg, None, (C.c_int * 1)(EGL_NONE))
        if ctx and egl.eglMakeCurrent(dpy, None, None, ctx):  # surfaceless: we draw into our own FBO
            return egl, proc
    sys.exit("no EGL GL context")


def main():
    t_proc = time.monotonic()
    ap = argparse.ArgumentParser()
    ap.add_argument("--usr", required=True, help="the AppImage's usr directory")
    ap.add_argument("--file", required=True)
    ap.add_argument("--enhance", choices=["off", "anime", "live"], default="anime")
    ap.add_argument("--apply", choices=["late", "async", "early", "after"], default="late")
    ap.add_argument("--size", default="3840x2160", help="the player's pixels (FBO)")
    ap.add_argument("--hwdec", default="auto-safe")
    ap.add_argument("--seek", type=float, default=0, help="exact seek on file-loaded, as the player's resume does")
    ap.add_argument("--mpv-cache", default="", help="gpu-shader-cache-dir; empty: mpv's default")
    ap.add_argument("--frames", type=int, default=30, help="stop after this many rendered frames")
    ap.add_argument("--budget", type=float, default=8.0)
    a = ap.parse_args()

    egl, proc = egl_context()
    t_egl = time.monotonic()
    w, h = (int(v) for v in a.size.split("x"))
    gl = {name: proc(name.encode(), *sig) for name, sig in {
        "glGenFramebuffers": (None, C.c_int, C.POINTER(C.c_uint)),
        "glBindFramebuffer": (None, C.c_uint, C.c_uint),
        "glGenTextures": (None, C.c_int, C.POINTER(C.c_uint)),
        "glBindTexture": (None, C.c_uint, C.c_uint),
        "glTexImage2D": (None, C.c_uint, C.c_int, C.c_int, C.c_int, C.c_int, C.c_int, C.c_uint, C.c_uint, C.c_void_p),
        "glFramebufferTexture2D": (None, C.c_uint, C.c_uint, C.c_uint, C.c_uint, C.c_int),
        "glCheckFramebufferStatus": (C.c_uint, C.c_uint),
        "glFinish": (None,),
    }.items()}
    tex, fbo = C.c_uint(), C.c_uint()
    gl["glGenTextures"](1, C.byref(tex))
    gl["glBindTexture"](GL_TEXTURE_2D, tex)
    gl["glTexImage2D"](GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, None)
    gl["glGenFramebuffers"](1, C.byref(fbo))
    gl["glBindFramebuffer"](GL_FRAMEBUFFER, fbo)
    gl["glFramebufferTexture2D"](GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0)
    if gl["glCheckFramebufferStatus"](GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE:
        sys.exit("FBO incomplete")

    m = C.CDLL(os.path.join(a.usr, "lib/libmpv.so.2"))
    m.mpv_create.restype = C.c_void_p
    for f in ("mpv_initialize", "mpv_set_option_string", "mpv_set_property_string", "mpv_command",
              "mpv_observe_property", "mpv_render_context_create", "mpv_render_context_render"):
        getattr(m, f).restype = C.c_int
    m.mpv_set_option_string.argtypes = [C.c_void_p, C.c_char_p, C.c_char_p]
    m.mpv_set_property_string.argtypes = [C.c_void_p, C.c_char_p, C.c_char_p]
    m.mpv_set_property_async.argtypes = [C.c_void_p, C.c_uint64, C.c_char_p, C.c_int, C.c_void_p]
    m.mpv_initialize.argtypes = [C.c_void_p]
    m.mpv_command.argtypes = [C.c_void_p, C.POINTER(C.c_char_p)]
    m.mpv_observe_property.argtypes = [C.c_void_p, C.c_uint64, C.c_char_p, C.c_int]
    m.mpv_wait_event.restype = C.POINTER(MpvEvent)
    m.mpv_wait_event.argtypes = [C.c_void_p, C.c_double]
    m.mpv_render_context_create.argtypes = [C.POINTER(C.c_void_p), C.c_void_p, C.POINTER(MpvRenderParam)]
    m.mpv_render_context_update.restype = C.c_uint64
    m.mpv_render_context_update.argtypes = [C.c_void_p]
    m.mpv_render_context_render.argtypes = [C.c_void_p, C.POINTER(MpvRenderParam)]
    m.mpv_render_context_free.argtypes = [C.c_void_p]
    m.mpv_get_property_string.restype = C.c_void_p
    m.mpv_get_property_string.argtypes = [C.c_void_p, C.c_char_p]
    m.mpv_free.argtypes = [C.c_void_p]

    hnd = m.mpv_create()
    opts = {"config": "no", "hwdec": a.hwdec, "keep-open": "yes", "idle": "yes", "ao": "null", "vo": "libmpv",
            "keepaspect": "yes", "terminal": "no"}
    if a.mpv_cache:
        opts["gpu-shader-cache-dir"] = a.mpv_cache
    for k, v in opts.items():
        m.mpv_set_option_string(hnd, k.encode(), v.encode())
    if m.mpv_initialize(hnd) < 0:
        sys.exit("mpv_initialize failed")
    t_mpv = time.monotonic()

    getproc = GETPROC(lambda _ctx, name: egl.eglGetProcAddress(name))
    init = GlInit(getproc, None)
    rctx = C.c_void_p()
    params = (MpvRenderParam * 3)((RP_API_TYPE, C.cast(C.c_char_p(b"opengl"), C.c_void_p)),
                                  (RP_GL_INIT, C.cast(C.pointer(init), C.c_void_p)), (0, None))
    if m.mpv_render_context_create(C.byref(rctx), hnd, params) < 0:
        sys.exit("render context failed")
    t_render_ctx = time.monotonic()
    target = GlFbo(fbo.value, w, h, 0)
    flip = C.c_int(0)
    rparams = (MpvRenderParam * 3)((RP_GL_FBO, C.cast(C.pointer(target), C.c_void_p)),
                                   (RP_FLIP_Y, C.cast(C.pointer(flip), C.c_void_p)), (0, None))

    shaders = ":".join(os.path.join(a.usr, "share/hx-mitemite/shaders", s) for s in CHAINS.get(a.enhance, []))

    def set_shaders():
        if not shaders:
            return
        if a.apply == "async":
            value = C.c_char_p(shaders.encode())
            m.mpv_set_property_async(hnd, 7, b"glsl-shaders", MPV_FORMAT_STRING, C.cast(C.pointer(value), C.c_void_p))
        else:
            m.mpv_set_property_string(hnd, b"glsl-shaders", shaders.encode())

    m.mpv_observe_property(hnd, 1, b"video-out-params/dw", MPV_FORMAT_INT64)
    if a.apply == "early":
        set_shaders()
    t0 = time.monotonic()
    argv = (C.c_char_p * 4)(b"loadfile", a.file.encode(), b"replace", None)
    m.mpv_command(hnd, argv)

    ms = lambda t: round((t - t0) * 1000, 1)
    marks = {}
    renders = []  # (ms since loadfile, duration ms, shaders set then)
    shaders_set = a.apply == "early" or not shaders
    frames = 0
    gap = 0.0  # the longest the loop (the thread that sets options and renders) was held up after the first frame
    last = time.monotonic()
    while time.monotonic() - t_proc < a.budget and frames < a.frames:
        now = time.monotonic()
        if frames:
            gap = max(gap, now - last)
        last = now
        while True:
            ev = m.mpv_wait_event(hnd, 0).contents
            if ev.event_id == 0:
                break
            now = time.monotonic()
            if ev.event_id == EV_START_FILE:
                marks.setdefault("start_file", ms(now))
            elif ev.event_id == EV_FILE_LOADED:
                marks.setdefault("file_loaded", ms(now))
                if a.seek > 0:
                    m.mpv_command(hnd, (C.c_char_p * 4)(b"seek", str(a.seek).encode(), b"absolute+exact", None))
            elif ev.event_id == EV_PLAYBACK_RESTART:
                marks.setdefault("playback_restart", ms(now))
            elif ev.event_id == EV_END_FILE:
                marks["end_file"] = ms(now)
            elif ev.event_id == EV_PROPERTY_CHANGE:
                p = C.cast(ev.data, C.POINTER(MpvEventProperty)).contents
                if p.format == MPV_FORMAT_INT64 and C.cast(p.data, C.POINTER(C.c_int64)).contents.value > 0:
                    marks.setdefault("video_out_params", ms(now))
                    if a.apply in ("late", "async") and not shaders_set:
                        set_shaders()
                        shaders_set = True
                        marks["shaders_set"] = ms(time.monotonic())
        if m.mpv_render_context_update(rctx) & UPDATE_FRAME:
            r0 = time.monotonic()
            m.mpv_render_context_render(rctx, rparams)
            gl["glFinish"]()
            r1 = time.monotonic()
            frames += 1
            renders.append((ms(r0), round((r1 - r0) * 1000, 1), shaders_set))
            if frames == 1:
                marks["first_frame"] = ms(r1)
                if a.apply == "after" and not shaders_set:
                    set_shaders()
                    shaders_set = True
                    marks["shaders_set"] = ms(time.monotonic())
            if shaders_set and shaders and "first_enhanced_frame" not in marks and renders[-1][0] >= marks.get(
                    "shaders_set", -1):
                marks["first_enhanced_frame"] = ms(r1)
        else:
            time.sleep(0.001)
    hw = m.mpv_get_property_string(hnd, b"hwdec-current")
    hwdec = C.cast(hw, C.c_char_p).value.decode() if hw else ""
    row = {"file": os.path.basename(a.file), "enhance": a.enhance, "apply": a.apply, "hwdec": hwdec,
           "gl_cache": os.environ.get("__GL_SHADER_DISK_CACHE_PATH", "default"), "mpv_cache": a.mpv_cache or "default",
           "seek": a.seek, "setup_ms": {"egl": round((t_egl - t_proc) * 1000, 1), "mpv_init": round((t_mpv - t_egl) * 1000, 1),
                                        "render_ctx": round((t_render_ctx - t_mpv) * 1000, 1)},
           **marks, "renders": renders[:8], "slowest_render": max((r[1] for r in renders), default=None),
           "longest_stall": round(gap * 1000, 1), "frames": frames}
    print(json.dumps(row, ensure_ascii=False), flush=True)
    m.mpv_render_context_free(rctx)
    os._exit(0)


if __name__ == "__main__":
    main()
