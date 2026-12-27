# Octave-band level change (dB) of each preset vs 原声, over the first dialogue segment, from the rendered wavs
import sys, json, subprocess, numpy as np
def load(path, t0, t1):
    raw = subprocess.run(['ffmpeg','-v','error','-ss',str(t0),'-to',str(t1),'-i',path,'-ac','1','-ar','48000','-f','f32le','-'],capture_output=True,check=True).stdout
    return np.frombuffer(raw, np.float32)
def bands(x):
    f = np.fft.rfftfreq(8192, 1/48000); w = np.hanning(8192); acc = np.zeros(len(f))
    for i in range(0, len(x)-8192, 4096): acc += np.abs(np.fft.rfft(x[i:i+8192]*w))**2
    out = {}
    for c in [63,125,250,500,1000,2000,4000,8000,16000]:
        m = (f >= c/np.sqrt(2)) & (f < c*np.sqrt(2)); out[c] = 10*np.log10(acc[m].sum()+1e-20)
    return out
seg = {'anime_stereo':(0.5,8),'live_stereo':(10,17.5),'film_51':(0.5,8)}
res = {}
for clip,(a,b) in seg.items():
    ref = bands(load(f'out/{clip}.off.wav',a,b)); res[clip] = {}
    for p in ['anime','live','surround']:
        s = bands(load(f'out/{clip}.{p}.wav',a,b))
        # relative to the 1 kHz change, so the shape shows apart from the overall gain
        res[clip][p] = {k: round((s[k]-ref[k])-(s[1000]-ref[1000]),1) for k in s}
        print(clip, p, res[clip][p])
json.dump(res, open('spectra.json','w'), indent=1)
