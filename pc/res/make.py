"""make.py OUT : the app's pictures and sounds. Icons are drawn by the console's own port/front/assets.py code, only larger."""
import sys, struct
from pathlib import Path
import numpy as np
OUT = Path(sys.argv[1]); OUT.mkdir(parents=True, exist_ok=True); FRONT = Path(__file__).resolve().parents[2] / 'port/front'
src = (FRONT / 'assets.py').read_text('utf-8').split('sheet = Image.new')[0].replace('OUT = Path(sys.argv[1]); OUT.mkdir(parents=True, exist_ok=True); ', '').replace('Path(__file__)', '_front')
g = {'_front': FRONT / 'assets.py'}; exec(compile(src, 'assets.py', 'exec'), g); Pen, S, Image = g['Pen'], g['S'], g['Image']
def upload(p): p.line([(50, 64), (50, 18)], 9); p.line([(31, 36), (50, 17), (69, 36)], 9); p.line([(14, 60), (14, 84), (86, 84), (86, 60)], 9)
def card(p): p.poly([(24, 10), (62, 10), (80, 28), (80, 90), (24, 90)]); [p.box(x, 18, x + 7, 34, 1, 0) for x in (32, 44, 56)]
def eject(p): p.poly([(50, 16), (86, 58), (14, 58)]); p.box(14, 70, 86, 83, 3)
def save(p): p.line([(50, 16), (50, 60)], 9); p.line([(31, 43), (50, 62), (69, 43)], 9); p.line([(14, 60), (14, 84), (86, 84), (86, 60)], 9)
def search(p): p.ring(43, 43, 28, 9); p.line([(64, 64), (85, 85)], 10)
def globe(p): p.ring(50, 50, 40, 8); p.line([(12, 50), (88, 50)], 7); p.line([(50, 12), (50, 88)], 7); [p.line([(50 + s * 19 * __import__('math').sin(t * .1571), 12 + t * 3.8) for t in range(21)], 7) for s in (-1, 1)]
def update(p): p.arc(50, 50, 33, 20, 160, 9); p.arc(50, 50, 33, 200, 340, 9); p.poly([(94, 44), (70, 47), (86, 23)]); p.poly([(6, 56), (30, 53), (14, 77)])
def tick(p): p.dot(50, 50, 40); p.line([(31, 51), (45, 65), (70, 37)], 9, 0)
def chip(p): p.box(24, 24, 76, 76, 7); p.box(36, 36, 64, 64, 3, 0); [(p.box(x, 9, x + 7, 27, 2), p.box(x, 73, x + 7, 91, 2), p.box(9, x, 27, x + 7, 2), p.box(73, x, 91, x + 7, 2)) for x in (32, 46.5, 61)]
want = {k: g['ICONS'][k] for k in ('pad', 'photo', 'note', 'film', 'book', 'camera', 'sound', 'info', 'lock')} | dict(upload=upload, card=card, eject=eject, save=save, search=search, tick=tick, globe=globe, update=update, chip=chip)
C = 192; sheet = Image.new('L', (C * len(want), C))
for i, f in enumerate(want.values()): p = Pen(); f(p); sheet.paste(p.i.resize((C - 16, C - 16), Image.LANCZOS), (i * C + 8, 8))
a = np.asarray(sheet); np.save(OUT / 'icons.npy', a) if '--npy' in sys.argv else None
Image.merge('RGBA', [Image.new('L', sheet.size, 255)] * 3 + [sheet]).save(OUT / 'icons.png', optimize=True)
(OUT / 'icons.h').write_text('// made by make.py\nenum Icon { ' + ', '.join('I_' + k.upper() for k in want) + ', ICONS };\n')
sizes = (16, 20, 24, 32, 48, 64, 256)      # the program's icon: the card on the Ocean colours
def logo(n):
    m = 1024; y = np.linspace(0, 1, m)[:, None]; bg = np.zeros((m, m, 3)); lo, hi = np.array((70, 170, 220)), np.array((8, 62, 128)); bg[:] = (lo * (1 - y) + hi * y)[:, None, :]
    im = Image.fromarray(bg.astype(np.uint8)).convert('RGBA'); mask = Image.new('L', (m, m)); g['ImageDraw'].Draw(mask).rounded_rectangle((0, 0, m - 1, m - 1), 230, fill=255); p = Pen(); card(p); c = p.i.resize((780, 780), Image.LANCZOS); im.paste(Image.new('RGBA', c.size, 'white'), (112, 122), c); im.putalpha(mask); return im.resize((n, n), Image.LANCZOS)
logo(256).save(OUT / 'app.ico', sizes=[(n, n) for n in sizes])
