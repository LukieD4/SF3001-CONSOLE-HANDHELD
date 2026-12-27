"""clean_card.py look|clean CARD KEEP [--also NAME ...] : takes away what nothing on the card uses any more.
look only lists it. clean first copies everything to KEEP on the PC and compares the copies, and only then deletes. What to take is in release/leftovers.json;
--also names more files or folders, for things only this card has. Never touches games, saves, settings, or a card without the factory menu v1.50 (v1.44 looks for games in 000 to 013)."""
import hashlib, json, os, shutil, sys
from pathlib import Path
W = Path(__file__).resolve().parents[1]; mode, C, K = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]); also = sys.argv[sys.argv.index('--also') + 1:] if '--also' in sys.argv else []
MENU = '4d153888a91024b20e93ae2c00afff386bfc90cf12595f1a1a8fa88b5162ba91'; L = json.loads((W / 'release/leftovers.json').read_text(encoding='utf-8'))
NEVER = {'cubegm', 'rootfs', 'retroarch', 'roms', 'ps', 'fc', 'sfc', 'gb', 'gbc', 'gba', 'md', 'sms', 'gg', 'mame', 'pce', 'ngpc', 'wsc', 'atari', 'photo', 'music', 'movie', 'ebook', 'bgm'}
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        while b := f.read(1 << 20): h.update(b)
    return h.hexdigest()
def files(p): return [p] if p.is_file() else sorted(x for x in p.rglob('*') if x.is_file())
if mode not in ('look', 'clean') or not (C / 'cubegm/rkgame').is_file() or sha(C / 'cubegm/rkgame') != MENU: sys.exit('not a card with the factory menu v1.50, or a wrong order')
empty = [C / n for n in L['empty'] if (C / n).is_dir() and not any((C / n).iterdir())]; take = []
for n, s in L['files'].items():
    p = C / n
    if p.is_file(): take.append(p) if sha(p) == s else print('left alone, not the file we know:', n)
for n in L['ours'] + also:
    p = C / n; top = Path(n).parts
    if '..' in top or Path(n).is_absolute() or (len(top) == 1 and n.lower() in NEVER): sys.exit(f'not that: {n}')
    if p.exists(): take.append(p)
total = 0
for p in take: f = files(p); z = sum(x.stat().st_size for x in f); total += z; print(f'{z / 1e6:9.1f} MB  {len(f):5} files  {p.relative_to(C).as_posix()}')
print(f'{total / 1e6:9.1f} MB in all, and {len(empty)} empty folders: {" ".join(p.name for p in empty)}')
if mode == 'look': sys.exit()
free = shutil.disk_usage(C).free; n = 0; copies = []
for p in take:
    for x in files(p):
        t = K / x.relative_to(C); t.parent.mkdir(parents=True, exist_ok=True)
        if t.exists() and t.name not in os.listdir(t.parent):      # a name like THESIM~1.SAV can be Windows' short name for another file here: it would overwrite that one
            t = K / 'name-clash' / x.relative_to(C).parent / x.name.replace('~', '-tilde-'); t.parent.mkdir(parents=True, exist_ok=True); print('another name on the PC:', t.relative_to(K).as_posix())
        shutil.copyfile(x, t); n += 1; copies.append((x, t))
        if t.stat().st_size != x.stat().st_size or sha(t) != sha(x): sys.exit(f'the copy of {x} is not right. Nothing was deleted')
if len({os.path.realpath(t).lower() for x, t in copies}) != n or any(sha(t) != sha(x) for x, t in copies): sys.exit('the copies are not all right. Nothing was deleted')      # once more, with everything in place
print(n, 'files copied to the PC and compared')
for p in take: shutil.rmtree(p) if p.is_dir() else p.unlink()
for p in [*empty, *{(C / n).parent for n in L['files']} - {C}]:
    if p.is_dir() and not any(p.iterdir()): p.rmdir()      # rmdir refuses a folder that holds anything
c = C / 'retroarch/retroarch.cfg'
if c.is_file():
    with open(c, 'r+b') as h: os.fsync(h.fileno())
print('still there:', [p.name for p in take + empty if p.exists()], f'- {(shutil.disk_usage(C).free - free) / 1e6:.0f} MB more room')
