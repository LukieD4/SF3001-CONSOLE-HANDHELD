"""Write a tiny original NES program: tile pattern, 440 Hz tone, background changes while A is held."""
import sys
c = bytearray(); fix = []; lab = {}
def e(*b): c.extend(b)
def sta(a): e(0x8D, a & 255, a >> 8)
def put(a, v): e(0xA9, v); sta(a)
def absx(op, name): e(op); fix.append((len(c), name)); e(0, 0)
def vbl(): e(0x2C, 0x02, 0x20, 0x10, 0xFB)
e(0x78, 0xD8, 0xA2, 0xFF, 0x9A); put(0x2000, 0); put(0x2001, 0); vbl(); vbl()
put(0x2006, 0x3F); put(0x2006, 0); e(0xA2, 0); l = len(c); absx(0xBD, 'pal'); sta(0x2007); e(0xE8, 0xE0, 0x20, 0xD0, (l - len(c) - 5) & 255)
put(0x2006, 0x20); put(0x2006, 0); e(0xA0, 4, 0xA2, 0); l = len(c); e(0x8A, 0x29, 0x1F); sta(0x2007); e(0xE8, 0xD0, (l - len(c) - 3) & 255); e(0x88, 0xD0, (l - len(c) - 3) & 255)
put(0x4015, 1); put(0x4000, 0xBF); put(0x4001, 0); put(0x4002, 0xFD); put(0x4003, 0)
put(0x2005, 0); sta(0x2005); put(0x2001, 0x0A)
lab['main'] = len(c); vbl(); put(0x4016, 1); put(0x4016, 0); e(0xAD, 0x16, 0x40, 0x29, 1, 0xAA)
put(0x2006, 0x3F); put(0x2006, 0); absx(0xBD, 'col'); sta(0x2007); put(0x2006, 0); sta(0x2006); sta(0x2005); sta(0x2005); absx(0x4C, 'main')
lab['pal'] = len(c); e(*([0x01, 0x16, 0x27, 0x30] * 8)); lab['col'] = len(c); e(0x01, 0x1A)
for at, n in fix: a = 0xC000 + lab[n]; c[at] = a & 255; c[at + 1] = a >> 8
c.extend(bytes(0x4000 - 6 - len(c))); c.extend(bytes([0, 0xC0] * 3))
chr_ = bytearray()
for t in range(512):
    n = t % 32
    chr_ += bytes((0xFF >> (n % 8)) & 0xFF if r < 7 - n // 5 else 0 for r in range(8)) + bytes((0xF0 if r % 4 < 2 else 0x0F) if n % 2 else 0 for r in range(8))
open(sys.argv[1], 'wb').write(b'NES\x1a\x01\x01\0\0' + bytes(8) + c + chr_)
