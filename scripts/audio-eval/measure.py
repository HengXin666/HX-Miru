# ffmpeg ebur128 summary (integrated loudness, LRA, true peak) of a file or a segment of it, and rendering
import subprocess, re, sys, json
def ebur(path, start=None, end=None, stereo=False):
    af = []
    if start is not None: af.append(f'atrim={start}:{end}')
    af.append('ebur128=peak=true:framelog=quiet')
    r = subprocess.run(['ffmpeg','-hide_banner','-nostats','-i',path,'-af',','.join(af),'-f','null','-'],capture_output=True,text=True).stderr
    s = r[r.rfind('Summary:'):]
    g = lambda k: float(re.search(k+r':\s+(-?[\d.]+|-inf)',s).group(1).replace('-inf','-120'))
    return dict(I=g('I'), LRA=g('LRA'), TP=g('Peak'))
def render(src, graph, out, extra=()):
    cmd=['ffmpeg','-v','error','-y','-i',src]+list(extra)+(['-af',graph] if graph else [])+['-c:a','pcm_f32le',out]
    subprocess.run(cmd,check=True)
