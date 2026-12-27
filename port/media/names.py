"""names.py OUT : glyph names and the three classic letter tables, from fontTools (put it on PYTHONPATH). The name list is Adobe's (BSD licence)."""
import sys
from fontTools.agl import AGL2UV as NEW, LEGACY_AGL2UV as OLD
AGL2UV = {n: u[0] for n, u in OLD.items() if len(u) == 1}; AGL2UV.update({n: u if isinstance(u, int) else u[0] for n, u in NEW.items()})
from fontTools.encodings.StandardEncoding import StandardEncoding as S
from fontTools.encodings.MacRoman import MacRoman as M
names = sorted(AGL2UV.items()); at = {n: i for i, (n, _) in enumerate(names)}
best = {}
for n in list(S) + list(M):
    if n in AGL2UV: best.setdefault(AGL2UV[n], n)
for n, u in sorted(NEW.items()): best.setdefault(u if isinstance(u, int) else u[0], n)
for n, u in names: best.setdefault(u, n) if len(n) < 4 or u not in best else None
def win(c):
    if c < 32: return None
    if c in (127, 129, 141, 143, 144, 157): return 'bullet'
    if c == 160: return 'space'
    if c == 173: return 'hyphen'
    return best.get(ord(bytes([c]).decode('cp1252')))
def row(l): return '{ ' + ','.join(str(at.get(n, -1) if n else -1) for n in l) + ' }'
o = ['/* made by names.py from the Adobe Glyph List (Copyright Adobe Systems, BSD licence) */', 'static const struct { const char *n; uint16_t u; } gname[] = {']
o.append(',\n'.join(', '.join('{"%s",%d}' % x for x in names[i:i + 12]) for i in range(0, len(names), 12)) + ' };')
o.append(f'#define GNAMES {len(names)}')
for t, l in (('enc_std', S), ('enc_mac', M), ('enc_win', [win(c) for c in range(256)])): o.append(f'static const int16_t {t}[256] = {row(l)};')
open(sys.argv[1], 'w', newline='\n').write('\n'.join(o) + '\n'); print(len(names), win(65), win(150), win(39), win(228))
