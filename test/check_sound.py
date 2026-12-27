"""Unpack the sound packets, check their headers and measure the pitch."""
import struct, sys
d = open(sys.argv[1], 'rb').read(); o = n = 0; pcm = bytearray()
while o + 16 <= len(d):
    m, lo, size, hi = struct.unpack_from('<4I', d, o); assert m == 0xffffffff and size % 4 == 0, f'bad packet at {o}'
    pcm += d[o + 16:o + 16 + size]; o += 16 + size; n += 1
s = struct.unpack('<%dh' % (len(pcm) // 2), pcm)[::2]; peak = max(map(abs, s)); first = next((i for i, v in enumerate(s) if abs(v) > 1000), 0); t = s[first:]
up = sum(1 for a, b in zip(t, t[1:]) if a < 0 <= b); jumps = sum(1 for a, b in zip(t, t[1:]) if abs(a - b) > 1500)
print(f'{n} packets, {len(s)/48000:.2f} s, peak {peak}, about {up * 48000 / max(1, len(t)):.0f} Hz, {jumps} clicks')
