# Test programmes (run in an empty dir holding speechA.wav and speechB.wav, two mono 48 kHz read-speech clips)
# Test programmes for the 音效 presets: synthetic but shaped like real mixes (quiet dialogue, loud music with
# transients, an explosion), stereo and 5.1, 48 kHz float. Levels are set in LUFS-ish via RMS targets.
import numpy as np, scipy.io.wavfile as w, scipy.signal as ss
SR = 48000
rng = np.random.default_rng(7)
def load(p):
    sr, x = w.read(p); x = x.astype(np.float64) / (32768 if x.dtype == np.int16 else 1); return x
def db(x): return 10 ** (x / 20)
def rms(x): return np.sqrt(np.mean(x ** 2) + 1e-20)
def at(x, dbfs): return x * db(dbfs) / rms(x)
def pink(n):
    X = np.fft.rfft(rng.standard_normal(n)); f = np.arange(len(X)); f[0] = 1; return np.fft.irfft(X / np.sqrt(f), n)
def music(sec):
    n = int(sec * SR); t = np.arange(n) / SR; out = np.zeros(n)
    chords = [[220, 277.2, 329.6], [196, 246.9, 293.7], [174.6, 220, 261.6], [196, 246.9, 293.7]]
    for i, ch in enumerate(chords * int(np.ceil(sec / 8))):
        s, e = int(i * 2 * SR), min(n, int((i + 1) * 2 * SR))
        if s >= n: break
        tt = t[s:e]
        for f0 in ch:
            for h in range(1, 12):
                out[s:e] += np.sin(2 * np.pi * f0 * h * tt + rng.uniform(0, 6)) / h * 0.3
    beat = int(0.5 * SR)
    for k in range(0, n - beat, beat):
        L = int(0.25 * SR); env = np.exp(-np.arange(L) / (0.04 * SR))
        out[k:k + L] += 1.2 * np.sin(2 * np.pi * (50 + 80 * env) * np.arange(L) / SR) * env  # kick
        if (k // beat) % 2:
            out[k:k + L] += 0.6 * rng.standard_normal(L) * np.exp(-np.arange(L) / (0.03 * SR))  # snare
    return out
def place(dst, x, start):
    s = int(start * SR); dst[s:s + len(x)] += x[:len(dst) - s]
A, B = load('speechA.wav'), load('speechB.wav')
DUR = 40; n = DUR * SR
# --- 番剧-like stereo: quiet dialogue, loud OP-style music, explosion
dlg = np.zeros(n); place(dlg, at(A, -30), 0.5); place(dlg, at(B, -34), 25.0)
amb = at(pink(n), -52)
mus = np.zeros(n); m = music(14); m *= np.r_[np.linspace(0, 1, SR), np.ones(len(m) - 2 * SR), np.linspace(1, 0, SR)]
place(mus, at(m, -13), 9.0)
boom = np.zeros(n); L = int(1.5 * SR); b = pink(L) * np.exp(-np.arange(L) / (0.35 * SR)); b = ss.lfilter(*ss.butter(2, 300 / (SR / 2)), b)
place(boom, b / np.max(np.abs(b)) * db(-0.3), 33.0)
left = dlg * 0.707 + amb + mus * 0.9 + boom; right = dlg * 0.707 + amb[::-1] + np.roll(mus, 240) * 0.9 + boom
st = np.stack([left, right], 1); st /= max(1, np.max(np.abs(st)) / db(-0.1))
w.write('anime_stereo.wav', SR, st.astype(np.float32))
# --- 真人-like stereo: two speakers 12 dB apart over a quiet music bed
live = np.zeros(n); place(live, at(A, -22), 1.0); place(live, at(B, -36), 10.0); place(live, at(A, -26), 20.0); place(live, at(B, -33), 29.0)
bed = at(music(DUR), -40)
lv = np.stack([live + bed + amb, live + np.roll(bed, 300) + amb[::-1]], 1)
w.write('live_stereo.wav', SR, lv.astype(np.float32))
# --- 5.1(side) film: FL FR FC LFE SL SR
fc = dlg * 1.0
fl = mus * 0.8 + amb; fr = np.roll(mus, 240) * 0.8 + amb[::-1]
sl = np.zeros(n); sr_ = np.zeros(n)
# a car passing left->right through the surrounds
L = 6 * SR; car = ss.lfilter(*ss.butter(2, [80 / (SR / 2), 2000 / (SR / 2)], 'band'), pink(L)); car = at(car, -24) * np.hanning(L)
pan = np.linspace(0, 1, L); place(sl, car * np.cos(pan * np.pi / 2), 2.0); place(sr_, car * np.sin(pan * np.pi / 2), 2.0)
place(sl, at(pink(4 * SR), -40), 18); place(sr_, at(pink(4 * SR), -40), 18)
lfe = ss.lfilter(*ss.butter(4, 100 / (SR / 2)), boom) * 0.8
mc = np.stack([fl, fr, fc, lfe, sl, sr_], 1); mc /= max(1, np.max(np.abs(mc)) / db(-0.1))
w.write('film_51_raw.wav', SR, mc.astype(np.float32))
import subprocess
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', 'film_51_raw.wav', '-af', 'aformat=channel_layouts=5.1(side)', '-c:a', 'pcm_f32le', 'film_51.wav'], check=True)
