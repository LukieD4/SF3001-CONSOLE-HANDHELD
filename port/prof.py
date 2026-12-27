"""prof.py LOG [WINDOW...] : name the functions in a log's [prof] lines. Needs the .sym files made by port/build scripts (build/debug)."""
import bisect, re, sys
from pathlib import Path
D = Path(__file__).resolve().parents[1] / 'build/debug'
def syms(name):
    f = D / (name + '.sym')
    if not f.exists(): return None
    s = sorted((int(p[0], 16), p[2]) for p in (l.split(None, 2) for l in f.read_text().splitlines()) if len(p) == 3 and p[1] in 'tTwWiV')
    return [a for a, _ in s], [n.strip() for _, n in s]
KIND = [('3D drawing', r'unai|gpu|renderer|Poly|poly|span|sprt|Sprt|line|vram|do_cmd|gte_?unai|Driver'), ('3D maths', r'^gte|GTE|^docop2|cp2'), ('sound', r'SPU|spu|audio|Audio|mix|MixXA|do_samples|resampl|decode_block|ADSR'),
        ('helping the game code', r'^lightrec_(rw|get_map|exit|reset_cycle|set_target|set_exit|cp|mfc|mtc|rfe|load|store|syscall|break|interp|execute|run|memset|check|next)|^get_next_block|^lightrec_plugin'),
        ('disc and video clips', r'cdr|cdra|CDR|mdec|idct|yuv|iso|xa_'), ('translating code', r'^_?jit|_emit|lightrec_(?!rw|store|load|mtc|cp|mfc)|regcache|optimiz|rec_|blockcache'),
        ('memory and hardware', r'psxHw|psxRcnt|lightrec|hw_|irq|psxMem|psxDma|dma|schedule|event'), ('picture to screen', r'sf3000|bgr|vout|blit|video_frame'), ('built-in BIOS', r'psxBios|hle')]
def kind(mod, fn):
    if mod == 'game': return "the game's own code"
    if mod.startswith(('libc', 'libm', 'libpthread', 'ld')): return 'system library and Linux'
    for k, r in KIND:
        if re.search(r, fn): return k
    return 'RetroArch, other' if mod == 'retroarch' else 'PlayStation core, other'
maps, wins, cur = [], [], None
for l in open(sys.argv[1], encoding='utf8', errors='replace'):
    if m := re.search(r'\[prof\] map (\w+)-(\w+) \S+ (\w+) \S+ \S+\s*(\S*)', l):
        a = tuple(int(x, 16) for x in m.groups()[:3]); maps = [x for x in maps if x[0] != a[0]] + [(*a, m[4].split('/')[-1])]
    elif m := re.search(r'\[prof\] samples (\d+) game (\d+) lost (\d+)', l):
        cur = dict(total=int(m[1]), game=int(m[2]), at={}, maps=list(maps), speed=speed); wins.append(cur)
    elif '[prof] at' in l:
        for p in l.split('at ', 1)[1].split():
            a, n = p.split(':'); cur['at'][int(a, 16)] = int(n)
    elif 'Speed:' in l: speed = l.split('Speed: ')[1].split(' Per')[0]
cache = {}
def name(pc, maps):
    for lo, hi, off, mod in maps:
        if lo <= pc < hi:
            if mod not in cache: cache[mod] = syms(mod)
            if not cache[mod]: return mod, '(' + (mod or 'unnamed memory') + ')'
            addr = pc + 16 if mod == 'retroarch' else pc + 16 - lo + off
            i = bisect.bisect_right(cache[mod][0], addr) - 1
            return mod, cache[mod][1][i] if i >= 0 else '?'
    return '?', '?'
pick = [int(x) for x in sys.argv[2:]] or range(len(wins)); fn, kd, tot = {}, {}, 0
for i in pick:
    w = wins[i]; k1 = {}; tot += w['total']
    for (mod, f), n in [(('game', ''), w['game'])] + [(name(a, w['maps']), n) for a, n in w['at'].items()]:
        k = kind(mod, f); k1[k] = k1.get(k, 0) + n; kd[k] = kd.get(k, 0) + n; fn[mod, f, k] = fn.get((mod, f, k), 0) + n
    print(f"{i:3} {w['speed']:28} {w['total']:5} samples |", ', '.join(f'{k} {100*n/max(1,w["total"]):.0f}%' for k, n in sorted(k1.items(), key=lambda x: -x[1])[:6]))
print('\nAll chosen windows:'); [print(f'  {100*n/max(1,tot):5.1f}%  {k}') for k, n in sorted(kd.items(), key=lambda x: -x[1])]
print('\nFunctions:'); [print(f'  {100*n/max(1,tot):5.1f}%  {mod}: {f[:90]}   [{k}]') for (mod, f, k), n in sorted(fn.items(), key=lambda x: -x[1])[:45]]
