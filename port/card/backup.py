"""backup.py CARD TO   : copy the console's system folders (never games or media) to TO, with a checked list of fingerprints.
backup.py restore FROM CARD : put files that differ or are missing back on a card. Never deletes and never formats."""
import hashlib, os, sys
from pathlib import Path
PARTS = ['cubegm', 'rootfs', 'retroarch', 'cubegm_v144', 'rootfs_v144', 'bios', 'root.dat', 'chkdsk.exe', 'Chkdsk.bat']
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        while b := f.read(1 << 20): h.update(b)
    return h.hexdigest()
def put(src, dst):
    h = hashlib.sha256(); dst.parent.mkdir(parents=True, exist_ok=True); tmp = dst.with_name(dst.name + '.part')
    with open(src, 'rb') as f, open(tmp, 'wb') as g:
        while b := f.read(1 << 20): h.update(b); g.write(b)
        g.flush(); os.fsync(g.fileno())
    os.replace(tmp, dst); return h.hexdigest()
# Windows gives long names a hidden short one, such as THESIM~1.SAV. A real file of that name must be written first, or it replaces the long one.
short_first = lambda name: '~' not in name.rsplit('/', 1)[-1]
def listing(root): return [l.rstrip('\n').split('  ', 1) for l in open(root / 'FILES.sha256', encoding='utf8')]
if len(sys.argv) == 4 and sys.argv[1] == 'restore':
    src, card = Path(sys.argv[2]), Path(sys.argv[3])
    if not (card / 'cubegm').is_dir() and not (card / 'roms').is_dir(): sys.exit(f'{card} does not look like the console card')
    n = 0
    for d in src.rglob('*'):
        if d.is_dir(): (card / d.relative_to(src)).mkdir(parents=True, exist_ok=True)
    todo = sorted(listing(src), key=lambda r: short_first(r[1]))
    for h, rel in todo:
        d = card / rel
        if d.exists() and sha(d) == h: continue
        if sha(src / rel) != h: sys.exit(f'the backup itself is damaged at {rel}; stopped')
        put(src / rel, d); n += 1
        if sha(d) != h: sys.exit(f'{rel} did not read back correctly; stopped')
    lost = [rel for h, rel in todo if not (card / rel).is_file() or (card / rel).stat().st_size != (src / rel).stat().st_size]
    if lost: sys.exit(f'missing or wrong at the end: {lost}')
    print(n, 'files put back, all read back correctly and still there'); sys.exit()
if len(sys.argv) != 3: sys.exit(__doc__)
card, to = Path(sys.argv[1]), Path(sys.argv[2])
if (to / 'FILES.sha256').exists(): sys.exit(f'{to} already holds a finished backup')
files = [f for p in PARTS for f in ([card / p] if (card / p).is_file() else sorted((card / p).rglob('*'))) if f.is_file()]
files.sort(key=lambda f: short_first(f.name))
rows, bad, size = [], [], 0
for f in files:
    rel = f.relative_to(card).as_posix()
    try:
        h = sha(f) if (to / rel).exists() else None      # carry on where an earlier run stopped
        rows.append((h if h and sha(to / rel) == h else put(f, to / rel), rel)); size += f.stat().st_size
    except OSError as e: bad.append((rel, str(e)))
for p in PARTS:
    for d in (card / p).rglob('*'):
        if d.is_dir(): (to / d.relative_to(card)).mkdir(parents=True, exist_ok=True)
wrong = [rel for h, rel in rows if not (to / rel).exists() or sha(to / rel) != h]
if bad or wrong: print('NOT COMPLETE. Could not read:', bad, 'Copied wrongly:', wrong); sys.exit(1)
with open(to / 'FILES.sha256', 'w', encoding='utf8', newline='\n') as o: o.writelines(f'{h}  {r}\n' for h, r in rows)
print(f'{len(rows)} files, {size / 1e6:.0f} MB, all copied and checked')
