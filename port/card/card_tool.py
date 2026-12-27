"""card_tool.py check|backup|install|undo|battery|battery-undo CARD : add RetroArch to an SF3000 card, or switch it off again.
battery: the battery icon pops up instead of staying on screen. battery-undo: the stock icon again.
Opens only cubegm settings, saves and four firmware files, plus its own retroarch folder. Never opens games, never deletes."""
import hashlib, os, re, shutil, sys, time
from pathlib import Path
W = Path(__file__).resolve().parents[2]; SRC = W / 'card'; BK = Path(os.environ.get('SF_BACKUP', W / 'card-backup'))
FW = Path(os.environ.get('SF_FIRMWARE') or (W / 'firmware-path.txt').read_text().strip())      # a good copy of the factory firmware v1.50 on this PC
BOOT = b'/mnt/sdcard/retroarch/boot/retroarch.vt3'; RUN = re.compile(rb'<autorun file="([^"]*)" driver="([^"]*)" />')
SAVES = ['cubegm/states', 'cubegm/saves', 'cubegm/memcards', 'cubegm/sstates', 'cubegm/cheats', 'cubegm/cores/.pcsx4all', 'cubegm/setting.xml', 'cubegm/recent.lst', 'cubegm/favorites.lst']
sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
def stop(m): print('STOPPED:', m); sys.exit(1)
def put(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    with open(dst, 'wb') as f: f.write(Path(src).read_bytes() if isinstance(src, Path) else src); f.flush(); os.fsync(f.fileno())
    if dst.read_bytes() != (src.read_bytes() if isinstance(src, Path) else src): stop(f'{dst} did not read back correctly')
def check(card, installing=True):
    if not (card / 'cubegm').is_dir(): stop(f'no cubegm folder on {card}')
    for f in ('icube', 'rkgame', 'setting.xml'):
        if not (card / 'cubegm' / f).is_file(): stop(f'cubegm/{f} is missing')
    for f in ('icube', 'rkgame'):
        if sha(card / 'cubegm' / f) != sha(FW / 'cubegm' / f): stop(f'cubegm/{f} is not the v1.50 file this was made for')
    x = (card / 'cubegm/setting.xml').read_bytes(); m = RUN.findall(x)
    if len(m) != 1 or m[0][1] or m[0][0] not in (b'', BOOT): stop(f'unexpected autorun setting: {m}')
    if installing:
        core = card / 'cubegm/cores/libemu_vrt.so'
        if core.exists() and sha(core) != sha(SRC / 'cubegm/cores/libemu_vrt.so') and b'/mnt/sdcard/retroarch/start.sh' not in core.read_bytes(): stop('cubegm/cores/libemu_vrt.so exists and is not ours')
        if (card / 'retroarch').exists() and not (card / 'retroarch/boot/retroarch.vt3').exists(): stop('a retroarch folder exists that is not ours')
        if shutil.disk_usage(card).free < 100e6: stop('less than 100 MB free')
    print('check passed; autorun is', 'ON' if m[0][0] else 'off'); return x
def backup(card):
    d = BK / time.strftime('%Y-%m-%d_%H%M%S'); n = bad = 0
    for s in SAVES:
        p = card / s
        for f in ([p] if p.is_file() else sorted(p.rglob('*')) if p.is_dir() else []):
            if not f.is_file(): continue
            t = d / f.relative_to(card); t.parent.mkdir(parents=True, exist_ok=True)
            try: a = f.read_bytes(); t.write_bytes(a); ok = f.read_bytes() == a == t.read_bytes()
            except OSError as e: ok = False; print('could not read', f, e)
            n += 1
            if not ok: bad += 1; print('PROBLEM:', f)
    if not n: stop('nothing found to back up')
    print(n, 'files copied to', d, '-', bad, 'problems')
    if not bad: (d / 'complete.txt').write_text('ok\n')
def install(card):
    x = check(card)
    if not list(BK.glob('*/complete.txt')): stop('run the backup first')
    n = 0
    for f in sorted(SRC.rglob('*')):
        if not f.is_file(): continue
        t = card / f.relative_to(SRC)
        if f.name == '.keep': t.parent.mkdir(parents=True, exist_ok=True); continue
        if 'config' in f.relative_to(SRC).parts and t.exists(): print('kept your own', t.name); continue     # options changed on the console
        put(f, t); n += 1
    old = card / 'cubegm/setting.xml.before-retroarch'
    if not old.exists(): put(x, old)
    put(RUN.sub(b'<autorun file="' + BOOT + b'" driver="" />', x), card / 'cubegm/setting.xml')     # last: switches it on
    print(n, 'files installed and read back; autorun ON')
def undo(card):
    x = check(card, False); put(RUN.sub(b'<autorun file="" driver="" />', x), card / 'cubegm/setting.xml')
    print('autorun off: the console starts as before. The added files are still there but unused.')
def battery(card, back=False):
    check(card, False); new = W / 'build/battery/cubevol'; d = card / 'rootfs/usr/bin'; cur, stock, tmp = d / 'cubevol', d / 'cubevol.stock', d / 'cubevol.new'
    orig = sha(FW / 'rootfs/usr/bin/cubevol'); src = FW / 'rootfs/usr/bin/cubevol' if back else new
    if not cur.is_file(): stop('rootfs/usr/bin/cubevol is missing')
    if sha(cur) == sha(src): print('nothing to do: already', 'stock' if back else 'installed'); return
    if sha(cur) != orig and not stock.exists(): stop('cubevol is not the v1.50 file this was made for')
    if stock.exists() and sha(stock) != orig: stop('cubevol.stock is not the original')
    put(src, tmp)                                       # written and read back before anything is swapped
    if not stock.exists(): os.rename(cur, stock)        # the original stays on the card
    os.replace(tmp, cur)
    if sha(cur) != sha(src) or sha(stock) != orig: stop('the new cubevol did not read back correctly')
    print('stock battery icon is back' if back else 'battery pop-up installed; the original is next to it as cubevol.stock')
if __name__ == '__main__':
    if len(sys.argv) != 3 or sys.argv[1] not in ('check', 'backup', 'install', 'undo', 'battery', 'battery-undo'): sys.exit(__doc__)
    dict(check=check, backup=backup, install=install, undo=undo, battery=battery, **{'battery-undo': lambda c: battery(c, True)})[sys.argv[1]](Path(sys.argv[2]))
