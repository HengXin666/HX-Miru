# Renders each test programme through each preset and prints BS.1770 loudness, LRA, true peak and per-segment
# loudness; usage: run.py anime_stereo,live_stereo,film_51 off,anime,live,surround
import os, sys, json; sys.path.insert(0, os.path.dirname(__file__)); os.makedirs('out', exist_ok=True)
from measure import *; from chains import CH
segs = {'anime_stereo':{'dlg1':(0.5,8),'music':(10,22),'dlg2':(25,32.5),'boom':(33,35)},
        'live_stereo':{'loud':(1,8),'quiet':(10,17.5),'mid':(20,27),'q2':(29,36.5)},
        'film_51':{'dlg1':(0.5,8),'music':(10,22),'dlg2':(25,32.5),'boom':(33,35)}}
res={}
for clip in sys.argv[1].split(','):
  for name in sys.argv[2].split(','):
    g = CH[name]; out=f'out/{clip}.{name}.wav'
    render(f"{clip}.wav", g, out, ["-ac","2"] if (clip=="film_51" and name!="surround") else [])
    r = ebur(out); r['seg']={k:round(ebur(out,*v)['I'],1) for k,v in segs[clip].items()}
    res[f'{clip}.{name}']=r; print(clip,name,json.dumps(r))
json.dump(res,open(f'res-{sys.argv[1]}-{sys.argv[2]}.json','w'),indent=1)
