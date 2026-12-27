"""fit.py FIRMWARE : does every text fit where the menu puts it? Measures with the console's fonts and lists what is too long."""
import sys
from pathlib import Path
from PIL import ImageFont
D = Path(__file__).parent; FW = Path(sys.argv[1]) / 'cubegm'; F = {}
def font(c, s):
    n = 0 if ord(c) < 0x2e80 and not 0x1100 <= ord(c) < 0x1200 else 2 if 0xac00 <= ord(c) < 0xd7b0 else 1
    if (n, s) not in F: F[n, s] = ImageFont.truetype(str([D.parent / 'media/fonts/DejaVuSans.ttf', FW / 'font.ttf', FW / 'Arial_kr.ttf'][n]), s)
    return F[n, s]
W = {}
def wide(t, s):
    for c in t:
        if (c, s) not in W: W[c, s] = round(font(c, s).getlength(c))
    return sum(W[c, s] for c in t)
def load(c): return sum([x.split('|') for x in (D / f'{c}.txt').read_text(encoding='utf-8').rstrip('\n').split('\n')[1:]], [])
en = load('en'); S, M, B = 15, 20, 27; rules = {}
def rule(keys, size, room):
    for k in keys: assert k in en, k; rules.setdefault(k, []).append((size, room))
g = [x.split('|') for x in (D / 'en.txt').read_text(encoding='utf-8').rstrip('\n').split('\n')[1:]]
rule(g[0][8:] + g[1] + g[5][:11:2] + ['Play all', 'Nothing is playing'], B, 570); rule(g[0][:8], S, 230); rule(g[2] + [x for x in g[4] if not x.endswith('.')] + g[5][1:10:2], S, 570)
rule([x for x in g[4] if x.endswith('.')], M, 560); rule(['Adult Mode, press Select'], S, 305); rule(g[8], S, 806)
rule(['Battery', 'Memory', 'SD card', 'Processor', 'Switched on for', 'Played in all'], M, 176); rule(['%ld of %ld MB free', '%.1f of %.1f GB free', '%ld h %ld min'], M, 310)
rule(g[9][5:9] + ['In a game', 'Your card', 'Hello, User!'], B, 560); rule(['Low Power Mode', 'Resolution'], M, 240); rule(['Master', 'Settings > Low Power Mode', 'Settings > Video Settings', 'Brightness', 'Tap: RetroArch Menu', 'Hold: Console Menu', 'Tap: Screenshot', 'Hold: Record / Stop', 'Next', 'Previous', 'Pause', 'Stop'], M, 390)
rule(g[10][2:7], S, 590); rule(['Choose allowed games', 'Unlocked', 'Child', 'Teen', 'Adult'], M, 590); rule(['Allowed for a child', 'Allowed for a teen', 'Allowed for adults, without the passcode'], M, 540)
rule(['Enter passcode'], B, 330); rule(['Wrong passcode', 'Wait %u s', 'Set a new one', 'with the PC app'], S, 205); rule(['Blocked content'], S, 180); rule(['Date and time'], S, 500); rule(g[11][:11] + g[11][11:13], M, 774)
rule(['Now playing', 'Paused'], S, 200)
hints = {806: ['Left / Right  Page        A  Done        B  Back', 'Left / Right  Choose      Up / Down  Change      A  Set      B  Cancel', 'A  Allow or not        Y  All or none        L1 / R1  Page        B  Back', 'A  Zoom      Y  Slide show      X  Delete      B  Back', 'A  Zoom      L1 / R1  Next      Y  Slide show      B  Back', 'A  Open      X  Delete      B  Back',
    'A  Pause    L1 / R1  Song    Left / Right  Time    Y  Shuffle    X  Repeat    Select  Screen off    B  Back', 'Paused    A  Play    Left / Right  10 s    L1 / R1  1 min    Y  Shape    X  Turn    Select  Sound track    B  Back', 'Select  Erase        Start  Back',
    'A  Open      Y  Favourite      L1 / R1  Jump      In a game: Start + Select for saves and recording'], 530: ['Left / Right  Choose      Up / Down  Change      A  Set      B  Cancel', 'Left / Right  Change      A  Done']}
def para(t, room):      # like tour_text
    lines, l, k = 1, '', 0; import re
    for w in re.findall(r'[\u2e80-\uabff\ud7b0-\uffee][、。，．：)]*|[^ \u2e80-\uabff\ud7b0-\uffee]+|[ ]+', t):
        if wide(l + w, M) > room and l.strip(): lines += 1; l = w.strip()
        else: l += w
    return lines
bad = 0
for f in sorted(D.glob('*.txt')):
    c = f.stem; to = dict(zip(en, load(c))); to.update({'Left / Right': '◄ ►', 'Up / Down': '▲ ▼'} if c != 'en' else {})
    for k, rs in rules.items():
        for size, room in rs:
            w = wide(to[k].replace('%%', '%').replace('%ld', '99').replace('%d', '99').replace('%.1f', '58.2').replace('%u', '30'), size)
            if w > room: print(c, w, '>', room, to[k]); bad += 1
    for room, hs in hints.items():
        for h in hs:
            l = '  '.join(' ' * 0 + to.get(p, p) if p.strip() else p for p in h.split('  ')); parts = h.split('  '); l = '  '.join(to.get(p.strip(), p.strip()) for p in parts); w = wide(l, S)
            if w > room: print(c, w, '>', room, l); bad += 1
    for n, page in (('first', g[9][1:5]), ('last', g[9][18:22])):
        y = 134 + sum(para(to[p], 636) * 25 + 13 for p in page)
        if y - 13 > 408: print(c, n, 'page of the tutorial ends at', y - 13); bad += 1
print(bad, 'too long')
