"""icons.py OUT.h : the small white pictures for the messages, in the drawing library's own format"""
import math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'battery'))
from look import Pic, WHITE, RED, DARK, S, BACK
def dot(p, x, y, r, c=WHITE): return p.lay(p.mask(lambda d: d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=255)), c)
def ring(p, x, y, r, w, a=0, b=360, c=WHITE): return p.lay(p.mask(lambda d: d.arc([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], a, b, fill=255, width=round(w * S))), c)
def card(p, k=1., c=WHITE, bg=DARK):      # k: size against a 28-pixel picture
    q = lambda *v: [x * k for x in v]
    p.poly([tuple(q(*t)) for t in ((6, 3), (17, 3), (22, 8), (22, 25), (6, 25))], c)
    for x in (8.5, 12, 15.5): p.box(*q(x, 5.5, x + 2, 10.5), .6 * k, bg)
    return p
def leaf():      # low power
    p = Pic(28, 28); p.lay(p.mask(lambda d: (d.pieslice([4 * S, 4 * S, 40 * S, 40 * S], 180, 270, fill=255))), (255, 255, 255), 0)
    m = p.mask(lambda d: d.ellipse([3 * S, 5 * S, 31 * S, 33 * S], fill=255)) * p.mask(lambda d: d.ellipse([-5 * S, -5 * S, 24 * S, 24 * S], fill=255)); p.lay(m, WHITE)
    return p.stroke(3.5, 24.5, 14, 14, 1.8, DARK).stroke(3, 25, 7, 21, 2.2, WHITE)
def batt(level, c=WHITE): p = Pic(28, 28).box(2, 8, 23.5, 20, 3.5, c, line=2).box(24.5, 11.5, 26.5, 16.5, 1, c); return p.box(5, 11, 5 + 15.5 * level, 17, 1.2, c)
def bolt(): return Pic(28, 28).poly([(16.5, 2), (6, 16), (13, 16), (11.5, 26), (22, 12), (15, 12)], WHITE)
def clock(): p = Pic(28, 28); ring(p, 14, 14, 11, 2.2); return p.stroke(14, 8, 14, 14.4, 2, WHITE).stroke(14, 14.4, 18, 17, 2, WHITE)
def phones(): p = Pic(28, 28); ring(p, 14, 15, 10.5, 2.4, 180, 360); return p.box(2.5, 14, 8, 24, 2, WHITE).box(20, 14, 25.5, 24, 2, WHITE)
def note(): p = Pic(28, 28); dot(p, 8.4, 21.4, 4.1); dot(p, 20.6, 19, 4.1); return p.box(9.9, 6.6, 12.5, 21.4, .4, WHITE).box(22.1, 4.2, 24.7, 19, .4, WHITE).poly([(9.9, 6.6), (24.7, 3.4), (24.7, 8.4), (9.9, 11.6)], WHITE)
def info(): p = Pic(28, 28); ring(p, 14, 14, 11.5, 2.2); dot(p, 14, 8.8, 1.5); return p.stroke(14, 13, 14, 19.5, 2.4, WHITE)
def heart(): p = Pic(28, 28); dot(p, 9.3, 10.5, 5.8); dot(p, 18.7, 10.5, 5.8); return p.poly([(4.3, 13.6), (23.7, 13.6), (14, 24.5)], WHITE)
def pad(): p = Pic(28, 28).box(2, 8, 26, 21, 6, WHITE).box(6, 13.4, 12, 15.6, .5, DARK).box(7.9, 11.5, 10.1, 17.5, .5, DARK); return dot(dot(p, 21, 12.6, 1.4, DARK), 17.8, 16.2, 1.4, DARK)
def moon(): p = Pic(28, 28); m = p.mask(lambda d: d.ellipse([3 * S, 4 * S, 23 * S, 24 * S], fill=255)) * (1 - p.mask(lambda d: d.ellipse([10 * S, 1 * S, 27 * S, 18 * S], fill=255))); return p.lay(m, WHITE)
def sun():
    p = Pic(28, 28); dot(p, 14, 14, 5)
    for t in range(8): a = t * math.pi / 4; p.stroke(14 + 8.4 * math.cos(a), 14 + 8.4 * math.sin(a), 14 + 11 * math.cos(a), 14 + 11 * math.sin(a), 2, WHITE)
    return p
def tunebar():      # cubevol's own bar, but for the music: a note on top, so that nobody takes it for the main volume
    p = Pic(32, 245).box(0, 0, 32, 245, 16, DARK, BACK).box(12, 41, 20, 233, 4, WHITE, .24); dot(p, 11, 27.4, 3.5); dot(p, 21, 25.2, 3.5)
    return p.box(12.4, 13.6, 14.5, 27.4, .4, WHITE).box(22.4, 11.4, 24.5, 25.2, .4, WHITE).poly([(12.4, 13.6), (24.5, 10.8), (24.5, 15.2), (12.4, 18)], WHITE)
def nocard():
    p = card(Pic(84, 84), 3.); return p.stroke(12, 70, 74, 12, 10, DARK).stroke(12, 70, 74, 12, 4.5, WHITE)
def camera(): p = Pic(28, 28).box(2, 8, 26, 23, 3, WHITE).box(9.5, 4.5, 18.5, 10, 1.5, WHITE); dot(p, 14, 15.4, 5.4, DARK); return dot(p, 14, 15.4, 3.2)
ICONS = dict(info=info(), camera=camera(), card=card(Pic(28, 28)), leaf=leaf(), low=batt(.18, RED), battery=batt(1), bolt=bolt(), clock=clock(), phones=phones(), heart=heart(), note=note(), pad=pad(), moon=moon(), sun=sun(), nocard=nocard(), newcard=card(Pic(84, 84), 3.), tunebar=tunebar())
if __name__ == '__main__':
    out = ['/* made by icons.py */', 'typedef struct { unsigned head, size; const unsigned *data; } pic_t;']
    for n, p in ICONS.items():
        b = p.data(); w = [int.from_bytes(b[i:i + 4], 'little') for i in range(0, len(b), 4)]
        out += [f'static const unsigned px_{n}[] = {{' + ','.join(map(str, w)) + '};', f'static const pic_t pic_{n} = {{ {5 | p.w << 10 | p.h << 21}u, {len(b)}, px_{n} }};']
    out.append('static const struct { const char *name; const pic_t *pic; } pics[] = { ' + ', '.join(f'{{ "{n}", &pic_{n} }}' for n in ICONS) + ' };')
    Path(sys.argv[1]).write_text('\n'.join(out) + '\n', newline='\n')
    if len(sys.argv) > 2:
        from PIL import Image
        s = Image.new('RGBA', (len(ICONS) * 90, 90), (40, 42, 52, 255)); [s.alpha_composite(Image.frombytes('RGBA', (p.w, p.h), p.data(), 'raw', 'BGRA').resize((84, 84), Image.LANCZOS), (i * 90 + 3, 3)) for i, p in enumerate(ICONS.values())]; s.save(sys.argv[2])
