"""make.py OUT : checks the translations against en.txt and packs them into the one file the console reads (menu/lang.txt).
Each language is a file here: its own name on the first line, then the same groups as en.txt, a line each, texts separated by |.
Arrows and button names need no translation. After the head (a line for every language: code, place, length, name) come the English texts and then each language, one text a line, in the same order."""
import re, sys
from pathlib import Path
D = Path(__file__).parent; ORDER = 'en de fr es it pt nl da sv no fi pl cs tr id vi ru mn el he cn tw jp ko'.split()
KEYS = [('Left / Right', '◄ ►'), ('Up / Down', '▲ ▼'), ('A, Right, Down', 'A, ►, ▼'), ('Left, Up', '◄, ▲'), ('Left / Right, L1 / R1', '◄ ►, L1 / R1')]
def spec(s): return sorted(re.sub(r'\d\$', '', x) for x in re.findall(r'%(?:\d\$)?[-+0-9.]*(?:ld|[a-zA-Z%])', s))
def order(s): return [re.sub(r'\d\$', '', x) for x in re.findall(r'%(?:\d\$)?[-+0-9.]*(?:ld|[a-zA-Z%])', s)]
def load(code):
    l = (D / f'{code}.txt').read_text(encoding='utf-8').rstrip('\n').split('\n'); return l[0], [x.split('|') for x in l[1:]]
en = load('en')[1]; bad = 0; body = {}; names = {}
for c in ORDER:
    names[c], g = load(c)
    if [len(x) for x in g] != [len(x) for x in en]: print(c, 'groups', [(i, len(x), len(y)) for i, (x, y) in enumerate(zip(g, en)) if len(x) != len(y)], len(g), len(en)); bad = 1; continue
    a, b = sum(en, []), sum(g, [])
    for x, y in zip(a, b):
        fmt = '%d' in x or '%s' in x or '%u' in x or '%ld' in x or '%.1f' in x
        if not y.strip() or '\t' in y or (fmt and (spec(x) != spec(y) or ('$' not in y and order(x) != order(y)))): print(c, 'format', repr(x), repr(y)); bad = 1
        if y != y.strip() and not y.startswith((', ', '、', '，')): print(c, 'spaces', repr(y)); bad = 1
    body[c] = '\n'.join(b + [y if c != 'en' else x for x, y in KEYS]) + '\n'
if len(set(sum(en, []))) != len(sum(en, [])): from collections import Counter; print('twice', [k for k, n in Counter(sum(en, [])).items() if n > 1]); bad = 1
if bad: sys.exit(1)
raw = {c: body[c].encode() for c in ORDER}; size = len(ORDER) * 60; at = size; head = ''
for c in ORDER: line = f'{c}\t{at}\t{len(raw[c])}\t{names[c]}'; head += line + ' ' * (59 - len(line.encode())) + '\n'; at += len(raw[c])
out = head.encode() + b''.join(raw[c] for c in ORDER); assert len(head.encode()) == size; Path(sys.argv[1]).write_bytes(out)
print(len(ORDER), 'languages,', raw['en'].count(b'\n'), 'texts,', len(out), 'bytes; most letters outside our own:', max((len({x for x in body[c] if ord(x) > 255}), c) for c in ORDER))
