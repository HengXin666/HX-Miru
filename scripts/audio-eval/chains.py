# The preset chains exactly as shipped, parsed from src/core/AudioEffect.cpp
import pathlib, re
ROOT = pathlib.Path(__file__).resolve().parents[2]
src = (ROOT / 'src/core/AudioEffect.cpp').read_text()
def const(name):
    m = re.search(r'const char %s\[\] = ((?:\s*"[^"]*")+);' % name, src)
    return ''.join(re.findall(r'"([^"]*)"', m.group(1)))
LIM = const('kLimiter')
SOFA = str(ROOT / 'third_party/sofa/sadie2-d1-horizontal.sofa')
CH = {'off': None, 'anime': const('kAnime') + ',' + LIM, 'live': const('kLive') + ',' + LIM,
      'surround': const('kSurroundHead') + SOFA + const('kSurroundTail') + ',' + LIM}
if __name__ == '__main__':
    for k, v in CH.items(): print(k, v)
