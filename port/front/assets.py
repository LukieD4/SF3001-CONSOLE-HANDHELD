"""assets.py OUT : draw the menu's icons, letters and start-up picture, and make its sounds. All original, except the Bitstream Vera font (free licence)."""
import math, struct, sys, wave
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
OUT = Path(sys.argv[1]); OUT.mkdir(parents=True, exist_ok=True); FONT = str(Path(__file__).with_name('Vera.ttf'))
blob = bytearray(); rows = []; lines = []
def add(img, x=0, y=0, adv=0):
    """Store a mask the way the sideways screen wants it: column by column, bottom to top"""
    a = np.asarray(img, np.uint8); h, w = a.shape; off = len(blob)
    blob.extend(a[::-1].T.tobytes()); rows.append((w, h, x, y, adv, off)); return len(rows) - 1

# ---- icons, drawn big on a 0..100 grid and shrunk
S = 12
class Pen:
    def __init__(s): s.i = Image.new('L', (100 * S, 100 * S)); s.d = ImageDraw.Draw(s.i)
    def p(s, v): return [c * S for c in v]
    def ring(s, x, y, r, w, f=255): s.d.ellipse(s.p((x - r, y - r, x + r, y + r)), outline=f, width=int(w * S))
    def dot(s, x, y, r, f=255): s.d.ellipse(s.p((x - r, y - r, x + r, y + r)), fill=f)
    def box(s, x0, y0, x1, y1, r=0, f=255, w=0): s.d.rounded_rectangle(s.p((x0, y0, x1, y1)), r * S, fill=None if w else f, outline=f if w else None, width=int(w * S))
    def line(s, pts, w, f=255):
        q = [tuple(s.p(p)) for p in pts]; s.d.line(q, fill=f, width=int(w * S), joint='curve')
        for x, y in pts: s.dot(x, y, w / 2, f)
    def poly(s, pts, f=255): s.d.polygon([tuple(s.p(p)) for p in pts], fill=f)
    def arc(s, x, y, r, a, b, w): s.d.arc(s.p((x - r, y - r, x + r, y + r)), a, b, fill=255, width=int(w * S))
def gear(p):
    for k in range(8):
        a = k * math.pi / 4; c, n = math.cos(a), math.sin(a)
        p.poly([(50 + r * c - t * n, 50 + r * n + t * c) for r, t in ((26, 9), (42, 6.5), (42, -6.5), (26, -9))])
    p.dot(50, 50, 31); p.dot(50, 50, 13, 0)
def clock(p): p.ring(50, 50, 38, 7); p.line([(50, 27), (50, 52), (66, 60)], 7)
def disc(p): p.dot(50, 50, 39); p.ring(50, 50, 16, 3.5, 0); p.dot(50, 50, 6, 0); p.d.pieslice(p.p((18, 18, 82, 82)), 292, 338, fill=120); p.d.pieslice(p.p((18, 18, 82, 82)), 112, 158, fill=120); p.dot(50, 50, 17.5); p.ring(50, 50, 16, 3, 0); p.dot(50, 50, 6, 0)
def cart(p): p.box(22, 12, 78, 88, 6); p.box(31, 21, 69, 57, 3, 0); [p.box(x, 72, x + 5, 88, 0, 0) for x in (32, 42, 53, 63)]
def tools(p): [p.box(x, y, x + 32, y + 32, 7) for x, y in ((15, 15), (53, 15), (15, 53))]; p.ring(69, 69, 16, 7)
def palette(p): p.dot(50, 50, 38); [p.dot(x, y, 6.5, 0) for x, y in ((33, 40), (48, 28), (65, 35))]; p.dot(68, 63, 11, 0); p.poly([(68, 52), (95, 60), (90, 85), (66, 74)], 0)
def sound(p): p.poly([(14, 38), (30, 38), (50, 20), (50, 80), (30, 62), (14, 62)]); p.arc(50, 50, 20, -45, 45, 7); p.arc(50, 50, 35, -45, 45, 7)
def spark(p): p.poly([(50, 8), (59, 41), (92, 50), (59, 59), (50, 92), (41, 59), (8, 50), (41, 41)]); p.dot(80, 20, 6); p.dot(20, 80, 5)
def info(p): p.ring(50, 50, 38, 7); p.dot(50, 32, 5.5); p.line([(50, 47), (50, 68)], 8)
def door(p): p.line([(56, 16), (22, 16), (22, 84), (56, 84)], 7); p.line([(42, 50), (82, 50)], 8); p.line([(66, 33), (83, 50), (66, 67)], 8)
def pad(p):
    p.box(8, 30, 92, 72, 21); p.box(26, 40, 33, 62, 1, 0); p.box(18.5, 47.5, 40.5, 54.5, 1, 0); p.dot(75, 44, 5, 0); p.dot(65, 57, 5, 0); p.box(46, 48, 54, 53, 2, 0)
def moon(p): p.dot(47, 52, 36); p.dot(63, 38, 31, 0)
def power(p): p.arc(50, 54, 33, -50, 230, 8); p.line([(50, 14), (50, 50)], 8)
def play(p): p.ring(50, 50, 38, 7); p.poly([(41, 32), (70, 50), (41, 68)])
def rows_(p): [p.box(14, y, 86, y + 9, 3) for y in (20, 37, 54, 71)]
def sun(p):
    p.dot(50, 50, 18)
    for k in range(8): a = k * math.pi / 4; p.line([(50 + r * math.cos(a), 50 + r * math.sin(a)) for r in (29, 38)], 7)
def leaf(p):
    a, b = Image.new('L', p.i.size), Image.new('L', p.i.size); ImageDraw.Draw(a).ellipse(p.p((14, 20, 110, 116)), fill=255); ImageDraw.Draw(b).ellipse(p.p((-14, -14, 86, 86)), fill=255)
    p.i.paste(ImageChops.multiply(a, b)); p.d = ImageDraw.Draw(p.i); p.line([(18, 82), (54, 46)], 5, 0); p.line([(14, 86), (26, 74)], 7)
def heart(p): p.dot(33, 38, 20.5); p.dot(67, 38, 20.5); p.poly([(15.5, 49), (84.5, 49), (50, 87)]); p.box(33, 36, 67, 52)
def dice(p): p.box(15, 15, 85, 85, 15); [p.dot(x, y, 7, 0) for x, y in ((33, 33), (67, 33), (50, 50), (33, 67), (67, 67))]
def pulse(p): p.line([(8, 54), (30, 54), (41, 24), (57, 80), (68, 54), (92, 54)], 8)
def photo(p): p.box(10, 18, 90, 82, 10); p.box(18, 26, 82, 74, 4, 0); p.dot(34, 42, 7); p.poly([(20, 73), (42, 50), (54, 62), (66, 46), (81, 64), (81, 73)])
def note(p): p.dot(30, 74, 13); p.dot(71, 66, 13); p.box(36, 22, 43, 74); p.box(77, 14, 84, 66); p.poly([(36, 22), (84, 12), (84, 28), (36, 38)])
def film(p): p.box(10, 20, 90, 80, 8); [p.box(x, y, x + 8, y + 7, 1.5, 0) for x in (17, 31, 46, 61, 75) for y in (25, 68)]; p.poly([(42, 38), (42, 62), (62, 50)], 0)
def book(p): p.poly([(50, 28), (38, 20), (10, 20), (10, 76), (38, 76), (50, 84)]); p.poly([(50, 28), (62, 20), (90, 20), (90, 76), (62, 76), (50, 84)]); p.line([(50, 30), (50, 82)], 4, 0); [p.line([(18, y), (40, y + 2)], 3.5, 0) for y in (35, 47, 59)]; [p.line([(60, y + 2), (82, y)], 3.5, 0) for y in (35, 47, 59)]
def camera(p): p.box(8, 28, 92, 82, 10); p.box(34, 17, 66, 34, 5); p.dot(50, 55, 19, 0); p.dot(50, 55, 12)
def lock(p): p.arc(50, 37, 21, 180, 360, 9); p.box(24.5, 36, 33.5, 52); p.box(66.5, 36, 75.5, 52); p.box(17, 46, 83, 90, 10); p.dot(50, 63, 6.5, 0); p.line([(50, 63), (50, 75)], 5.5, 0)
def globe(p): p.ring(50, 50, 39, 7); p.d.ellipse(p.p((31, 11, 69, 89)), outline=255, width=6 * S); p.line([(13, 50), (87, 50)], 6); p.line([(20, 30), (80, 30)], 5); p.line([(20, 70), (80, 70)], 5)
def turn(p): p.box(30, 36, 70, 64, 5); p.box(36, 42, 64, 58, 2, 0); p.arc(50, 50, 38, 200, 330, 7); p.poly([(72, 34), (95, 36), (88, 14)]); p.arc(50, 50, 38, 20, 150, 7); p.poly([(28, 66), (5, 64), (12, 86)])
ICONS = dict(gear=gear, photo=photo, note=note, film=film, book=book, camera=camera, clock=clock, disc=disc, cart=cart, tools=tools, palette=palette, sound=sound, spark=spark, info=info, door=door, pad=pad, moon=moon, power=power, play=play, lines=rows_, sun=sun, leaf=leaf, heart=heart, dice=dice, pulse=pulse, lock=lock, globe=globe, turn=turn)
sheet = Image.new('L', (len(ICONS) * 80, 80), 40)
for n, (name, f) in enumerate(ICONS.items()):
    p = Pen(); f(p); big = p.i.resize((72, 72), Image.LANCZOS); a = add(big); b = add(p.i.resize((40, 40), Image.LANCZOS))
    lines.append(f'#define ICON_{name.upper()} {a}   /* {b} is the small one */'); sheet.paste(big, (n * 80 + 4, 4))
lines.append('static const struct { const char *name; int icon; } icon_names[] = { ' + ', '.join(f'{{ "{n}", ICON_{n.upper()} }}' for n in ICONS) + ' };')
sheet.save(OUT / 'icons.png')

# ---- small signs for the top corner: battery outline (its level is drawn by the menu), charging bolt, low power leaf
def tiny(f, w, h): p = Pen(); f(p); return add(p.i.crop((0, 0, 100 * S, 100 * S * h // w)).resize((w, h), Image.LANCZOS))
lines.append(f"#define SIGN_BATTERY {tiny(lambda p: (p.box(2, 2, 90, 48, 12, 255, 6), p.box(93, 16, 99, 34, 2)), 34, 17)}")
lines.append(f"#define SIGN_BOLT {tiny(lambda p: p.poly([(60, 2), (18, 58), (46, 58), (38, 98), (82, 40), (54, 40)]), 17, 17)}")
lines.append(f"#define SIGN_LEAF {tiny(leaf, 18, 18)}")

# ---- letters: 32..255, three sizes
for tag, size in (('SMALL', 15), ('MID', 20), ('BIG', 27)):
    f = ImageFont.truetype(FONT, size); up, down = f.getmetrics(); first = len(rows)
    for c in range(32, 256):
        ch = chr(c); adv = round(f.getlength(ch)); l, t, r, b = f.getbbox(ch)
        if 126 < c < 160 or r <= l or b <= t: rows.append((0, 0, 0, 0, adv if not 126 < c < 160 else 0, 0)); continue
        g = Image.new('L', (r - l, b - t)); ImageDraw.Draw(g).text((-l, -t), ch, fill=255, font=f); add(g, l, t, adv)
    lines.append(f'#define FONT_{tag} {first}\n#define FONT_{tag}_H {up + down}')

# ---- the name, wide-spaced, with its glow
def word(text, size, gap):
    k = 4; f = ImageFont.truetype(FONT, size * k); w = sum(f.getlength(c) for c in text) + gap * k * (len(text) - 1)
    m = Image.new('L', (int(w) + 80 * k, (size + 80) * k)); d = ImageDraw.Draw(m); x = 40 * k
    for c in text: d.text((x, 40 * k), c, fill=255, font=f, anchor='lt'); x += f.getlength(c) + gap * k
    m = m.resize((m.width // k, m.height // k), Image.LANCZOS); g = m.filter(ImageFilter.GaussianBlur(11)).point(lambda v: min(255, v * 2)); return m, g
name, glow = word('SF3001', 58, 20); lines.append(f'#define NAME {add(name)}\n#define NAME_GLOW {add(glow)}')
y, x = np.mgrid[-90:90, -90:90] + .5; r = np.clip(1 - np.hypot(x, y) / 90, 0, 1); lines.append(f'#define HALO {add((r ** 2 * 255).astype(np.uint8))}')

# ---- start-up picture: loaded by the start-up chip, so exactly the stock file's shape (480 x 854, 32-bit, on its side)
NAME_DIM = 0.35
land = Image.new('RGB', (854, 480)); v = name.point(lambda a: int(a * NAME_DIM)); land.paste(Image.merge('RGB', (v, v, v)), ((854 - v.width) // 2, (480 - v.height) // 2))
side = land.rotate(-90, expand=True); px = np.asarray(side)[:, :, ::-1]; bgra = np.dstack([px, np.full(px.shape[:2], 255, np.uint8)]).astype(np.uint8)
head = struct.pack('<2sIHHI', b'BM', 1639752, 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, 480, -854, 1, 32, 0, 1639682, 2834, 2834, 0, 0)
(OUT / 'xgame-logo.bmp').write_bytes(head + bgra.tobytes()); land.save(OUT / 'bootlogo.png')

# ---- sounds, 48000 Hz
R = 48000
def tone(f, n, a, decay, parts=((1, 1),)):
    t = np.arange(int(n * R)) / R; e = np.minimum(t / a, 1) * np.exp(-t / decay); return sum(g * np.sin(2 * np.pi * f * m * t) for m, g in parts) * e
def mix(*layers):
    n = max(int(at * R) + len(s) for at, s in layers); o = np.zeros(n)
    for at, s in layers: i = int(at * R); o[i:i + len(s)] += s
    return o
soft = ((1, 1), (2.004, .22), (3.01, .08)); bell = ((1, 1), (2, .15))
# nothing under 290 Hz: the console's small speaker can only rattle at deep notes
round_ = ((1, 1), (2, .12), (3, .03))
chime = mix((0, tone(293.7, 3.4, .45, 1.2, round_) * .3), (0, tone(440, 3.4, .55, 1.2, round_) * .22), (.35, tone(587.3, 2.9, .03, .8, round_) * .3), (.62, tone(880, 2.7, .03, .8, round_) * .24), (.95, tone(1480, 2.4, .03, .7, ((1, 1),)) * .13))
echo = np.zeros(len(chime) + R // 2)
for k, g in enumerate((1, .28, .16, .08)): o = int(k * .11 * R); echo[o:o + len(chime)] += chime * g
chime = echo[:int(3.6 * R)]; chime *= np.minimum(1, (len(chime) - np.arange(len(chime))) / (.4 * R)); chime *= .42 / np.abs(chime).max()
SOUNDS = dict(chime=chime, move=tone(1250, .05, .004, .011) * .2, slide=mix((0, tone(820, .05, .003, .014) * .14), (.012, tone(1090, .05, .003, .014) * .1)),
              open=mix((0, tone(587, .22, .004, .06, bell) * .22), (.06, tone(880, .3, .004, .09, bell) * .22)), back=mix((0, tone(660, .12, .003, .03) * .16), (.045, tone(440, .16, .003, .04) * .18)))
pcm = bytearray(); lines.append('typedef struct { unsigned at, len; } snd_t;')
for n, s in SOUNDS.items():
    s = s * np.minimum(1, (len(s) - np.arange(len(s))) / 200); d = (np.clip(s, -1, 1) * 32767).astype('<i2').tobytes()
    lines.append(f'static const snd_t SND_{n.upper()} = {{ {len(pcm) // 2}, {len(d) // 2} }};'); pcm += d
    with wave.open(str(OUT / f'{n}.wav'), 'wb') as w: w.setparams((1, 2, R, 0, 'NONE', '')); w.writeframes(d)
(OUT / 'masks.bin').write_bytes(blob); (OUT / 'sounds.bin').write_bytes(pcm)
tab = ',\n'.join('{%d,%d,%d,%d,%d,%d}' % r for r in rows)
(OUT / 'assets.h').write_text('/* made by assets.py */\ntypedef struct { unsigned short w, h; short x, y; unsigned short adv; unsigned at; } mask_t;\nstatic const mask_t masks[] = {\n' + tab + '};\n' + '\n'.join(lines) + '\n', newline='\n')
print(len(rows), 'pictures', len(blob) // 1024, 'KB; sounds', len(pcm) // 1024, 'KB; logo', (OUT / 'xgame-logo.bmp').stat().st_size, 'bytes')
