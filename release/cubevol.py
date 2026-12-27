"""cubevol.py make STOCK OURS OUT.patch | apply STOCK PATCH OUT : the battery and volume pictures as changes to the factory's cubevol.
Only our own bytes are in the patch. The PC app applies it to the copy already on the card, so the factory program itself is never published.
Format: "SF3P", number of pieces, then for each: where, how long, the bytes (32-bit little-endian numbers). The size stays the same."""
import hashlib, struct, sys
from pathlib import Path
def make(a, b):
    assert len(a) == len(b); out = []; i = 0
    while i < len(a):
        if a[i] == b[i]: i += 1; continue
        j = i
        while j < len(a) and a[j] != b[j]: j += 1
        out.append((i, b[i:j])); i = j
    return b'SF3P' + struct.pack('<I', len(out)) + b''.join(struct.pack('<II', o, len(d)) + d for o, d in out)
def apply(a, p):
    assert p[:4] == b'SF3P'; d = bytearray(a); at = 8
    for _ in range(struct.unpack_from('<I', p, 4)[0]): o, n = struct.unpack_from('<II', p, at); at += 8; assert o + n <= len(d); d[o:o + n] = p[at:at + n]; at += n
    assert at == len(p); return bytes(d)
if __name__ == '__main__':
    if len(sys.argv) != 5: sys.exit(__doc__)
    a, b = (Path(x).read_bytes() for x in sys.argv[2:4]); out = Path(sys.argv[4])
    if sys.argv[1] == 'make': p = make(a, b); assert apply(a, p) == b; out.write_bytes(p); print('from', hashlib.sha256(a).hexdigest(), '\nto  ', hashlib.sha256(b).hexdigest(), '\n', len(p), 'bytes')
    else: out.write_bytes(apply(a, b))
