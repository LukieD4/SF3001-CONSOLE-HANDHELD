"""look.py IN OUT : gives cubevol a white volume bar, brightness bar and battery (red at 10%). IN is what patch.py made.
The pictures are our own, drawn here, and go where the stock ones were. A few numbers in the code change sizes and places."""
import hashlib, math, struct, sys
import numpy as np
from PIL import Image, ImageDraw
IN = '35976425c3ce498d1a4c02693ae8a6a560f0d43f8817e27606be9454fb335eed'
S = 8; WHITE = (255, 255, 255); RED = (255, 62, 52); DARK = (12, 13, 18)
BACK = .64                                              # how dark the see-through capsule is
TRACK_TOP, TRACK_H, TRACK_W, ICON_Y = 41, 192, 8, 21    # inside the 32x245 bar picture; the white fill is TRACK_H high at 100%

class Pic:
    """Shapes drawn 8 times too large, then shrunk, so that edges are smooth. Colour is not multiplied by the transparency, as the library wants it"""
    def __init__(s, w, h): s.w, s.h = w, h; s.c = np.zeros((h, w, 3)); s.a = np.zeros((h, w))
    def mask(s, f):
        m = Image.new('L', (s.w * S, s.h * S)); f(ImageDraw.Draw(m)); return np.asarray(m.resize((s.w, s.h), Image.BOX), float) / 255
    def lay(s, m, colour, strength=1.):
        a = m * strength; out = a + s.a * (1 - a); k = np.where(out > 0, out, 1)
        s.c = (np.array(colour, float) * a[..., None] + s.c * (s.a * (1 - a))[..., None]) / k[..., None]; s.a = out; return s
    def box(s, x0, y0, x1, y1, r, colour, strength=1., line=0):
        def f(d):
            d.rounded_rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], r * S, fill=255)
            if line: d.rounded_rectangle([(x0 + line) * S, (y0 + line) * S, (x1 - line) * S - 1, (y1 - line) * S - 1], max(r - line, 0) * S, fill=0)
        return s.lay(s.mask(f), colour, strength)
    def poly(s, pts, colour, strength=1.): return s.lay(s.mask(lambda d: d.polygon([(x * S, y * S) for x, y in pts], fill=255)), colour, strength)
    def stroke(s, x0, y0, x1, y1, w, colour, strength=1.):
        def f(d):
            d.line([x0 * S, y0 * S, x1 * S, y1 * S], fill=255, width=round(w * S))
            for x, y in ((x0, y0), (x1, y1)): d.ellipse([(x - w / 2) * S, (y - w / 2) * S, (x + w / 2) * S, (y + w / 2) * S], fill=255)
        return s.lay(s.mask(f), colour, strength)
    def arc(s, x, y, r, half, w, colour):
        def f(d):
            d.arc([(x - r - w / 2) * S, (y - r - w / 2) * S, (x + r + w / 2) * S, (y + r + w / 2) * S], -half, half, fill=255, width=round(w * S))
            for t in (-half, half): cx, cy = x + r * math.cos(math.radians(t)), y + r * math.sin(math.radians(t)); d.ellipse([(cx - w / 2) * S, (cy - w / 2) * S, (cx + w / 2) * S, (cy + w / 2) * S], fill=255)
        return s.lay(s.mask(f), colour)
    def data(s): return np.dstack([s.c[..., ::-1].round(), (s.a * 255).round()]).clip(0, 255).astype('u1').tobytes()

def battery(level):         # 1 = 10%, 2..5 = 25, 50, 75, 100%, 6 = charging
    p = Pic(60, 24).box(0, 0, 60, 24, 12, DARK, .84 if level == 1 else BACK); c = RED if level == 1 else WHITE
    p.box(9, 5, 48, 19, 4.5, c, line=2 if level == 1 else 1.5).box(49, 9.5, 51, 14.5, 1, c)
    if level == 6:                                      # the bolt stands out of the battery, with a gap around it
        cut = p.mask(lambda d: d.polygon([(x * S, y * S) for x, y in ((33.9, -1), (17.4, 15.3), (25, 15.3), (22.6, 25), (39.6, 8.7), (32, 8.7))], fill=255)); k = (1 - cut)[..., None]
        base = Pic(60, 24).box(0, 0, 60, 24, 12, DARK, BACK); p.c = p.c * k + base.c * (1 - k); p.a = p.a * k[..., 0] + base.a * cut
        return p.poly([(31.6, 2.2), (21.4, 13.4), (27.6, 13.4), (25.4, 21.8), (35.6, 10.6), (29.4, 10.6)], c)
    w = 33 * {1: .15, 2: .25, 3: .5, 4: .75, 5: 1}[level]
    return p.box(12, 8, 12 + w, 16, min(2, w / 2), c)
def bar(icon):
    p = Pic(32, 245).box(0, 0, 32, 245, 16, DARK, BACK); x = 16; y = ICON_Y
    p.box(x - TRACK_W / 2, TRACK_TOP, x + TRACK_W / 2, TRACK_TOP + TRACK_H, TRACK_W / 2, WHITE, .24)
    if icon == 'volume':
        p.box(6, y - 3.2, 11, y + 3.2, 1, WHITE).poly([(8.5, y - 3), (14.5, y - 7.6), (14.5, y + 7.6), (8.5, y + 3)], WHITE)
        return p.arc(14.2, y, 4, 48, 1.7, WHITE).arc(14.2, y, 8, 48, 1.7, WHITE)
    p.lay(p.mask(lambda d: d.ellipse([(x - 4.2) * S, (y - 4.2) * S, (x + 4.2) * S, (y + 4.2) * S], fill=255)), WHITE)
    for t in range(8): a = t * math.pi / 4; p.stroke(x + 7 * math.cos(a), y + 7 * math.sin(a), x + 9 * math.cos(a), y + 9 * math.sin(a), 1.7, WHITE)
    return p
def mute(): return Pic(24, 24).stroke(4, 4, 20, 20, 5, DARK, .92).stroke(4, 4, 20, 20, 1.9, WHITE)
def empty():                # the stock 'battery is empty' warning, which fades in and out
    p = Pic(94, 216).box(0, 0, 94, 216, 26, DARK, .66).box(39, 34, 55, 41, 2.5, WHITE).box(20, 43, 74, 182, 11, WHITE, line=4)
    return p.box(27, 160, 67, 175, 4, RED).box(43, 70, 51, 118, 4, RED).box(42.5, 128, 51.5, 137, 4.5, RED)

def picture(d, desc, p, at=None, room=None):
    """Puts p where the picture described at 'desc' was, or in the free space 'at'"""
    head, size, old = struct.unpack_from('<3I', d, desc - 0x400000); assert head & 31 == 5
    b = p.data(); at = at or old; assert len(b) <= (room or size), 'no room'
    d[at - 0x400000:at - 0x400000 + len(b)] = b; struct.pack_into('<3I', d, desc - 0x400000, 5 | p.w << 10 | p.h << 21, len(b), at)
def li(reg, v): return 0x24000000 | {'a1': 5, 'a2': 6, 'a3': 7}[reg] << 16 | v & 0xffff

def main(src, dst):
    d = bytearray(open(src, 'rb').read()); size = len(d); assert hashlib.sha256(d).hexdigest() == IN, 'not our battery build of cubevol'
    def put(a, old, new): assert struct.unpack_from('<I', d, a - 0x400000)[0] == old, hex(a); struct.pack_into('<I', d, a - 0x400000, new)
    for lv, desc in {1: 0x42e040, 2: 0x413580, 3: 0x42c9a0, 4: 0x408da0, 5: 0x40a440, 6: 0x42afc0}.items(): picture(d, desc, battery(lv))
    picture(d, 0x42f6e0, bar('volume')); picture(d, 0x40bae0, bar('brightness')); picture(d, 0x414c20, empty())
    fill, room = 0x4289a0, 9744; d[fill - 0x400000:fill - 0x400000 + room] = bytes(room)    # the green picture goes: the fill becomes a plain white rounded shape
    picture(d, 0x428980, Pic(1, 1)); picture(d, 0x42c660, mute(), fill + 64, room - 64)
    for a in (0x407258, 0x40737c, 0x40772c, 0x40782c): put(a, li('a1', 8230), li('a1', TRACK_W))    # fill: width in pixels
    for a in (0x40723c, 0x407710): put(a, li('a2', 78), li('a2', TRACK_H))                         # its greatest height
    for a in (0x40724c, 0x407720): put(a, 0x34c62000, 0x34c60000)                                  # height in pixels, not per cent
    for a in (0x407374, 0x407824): put(a, 0x36062000, 0x36060000)
    assert struct.unpack_from('<d', d, 0x39150)[0] == .788; struct.pack_into('<d', d, 0x39150, TRACK_H / 100 + 1e-6)
    for a in (0x407388, 0x407838): put(a, li('a3', 9196), li('a3', TRACK_TOP + TRACK_H - 255))      # where its lower end sits
    for a in (0x4073a8, 0x407858): put(a, 0x00002825, li('a1', 255))
    for a in (0x407450, 0x407900): put(a, li('a1', 6), li('a1', 0))                                # no grey frame ...
    for a in (0x4073f8, 0x4078a8): put(a, li('a2', 8272), li('a2', 0))                             # ... nor the scroll mark that hid behind it
    for a in (0x407404, 0x4078b4): put(a, li('a1', 8232), li('a1', 0))
    put(0x406f70, li('a3', -20), li('a3', -14)); put(0x406f78, li('a2', 20), li('a2', 18))         # battery in line with the bars
    put(0x407518, li('a2', 8200), li('a2', 30)); put(0x407534, li('a2', 8212), li('a2', 0)); put(0x40752c, li('a3', 8197), li('a3', ICON_Y - 5))
    assert len(d) == size; open(dst, 'wb').write(d); print('white look:', hashlib.sha256(d).hexdigest())
if __name__ == '__main__': main(sys.argv[1], sys.argv[2])
