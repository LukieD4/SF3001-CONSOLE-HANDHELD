"""menu.py install|undo CARD : our start-up picture and menu. undo puts back what the full backup holds. Never opens games, never deletes."""
import os, re, sys
from pathlib import Path
W = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(Path(__file__).parent))
import card_tool as t
if len(sys.argv) != 3 or sys.argv[1] not in ('install', 'undo'): sys.exit(__doc__)
card = Path(sys.argv[2]); R = card / 'retroarch'; B = W / 'card-backup/full-2026-12-26'; undo = sys.argv[1] == 'undo'
LOGO, START, CFG = 'cubegm/xgame-logo.bmp', 'retroarch/start.sh', 'retroarch/retroarch.cfg'; KEY = re.compile(rb'(?m)^quit_on_close_content = "[^"\r\n]*"')
EARLIER = ['9ed6e3ca627a9a9d72fa561f7ed256369feaa5680926d32550e62d75382c2abe', '6011de6554d73cc201d41e8d3d0aa18ecdeaa9119bcbf5d3a234f3ad408054c6', 'dbe5480a360f1942fa16c710b582f5d0e9254c87149520156cd1fdd22a1798c1', 'e649de1c0d6b646f025fb8149a79e3dfb06f07b7b638fbc0d403e26c51cd7dca', '70c68731af2ee8763076b8f53cd7acc212cb0e365fb5452b0d4d781f6cf4214b']      # start.sh of our earlier menus
new = {LOGO: W / 'build/front/xgame-logo.bmp', START: W / 'port/launcher/start.sh'}
def swap(src, dst):      # written aside and read back first, so a pulled card cannot leave half a file
    tmp = dst.with_name(dst.name + '.new'); t.put(src, tmp); os.replace(tmp, dst)
    if dst.read_bytes() != (src.read_bytes() if isinstance(src, Path) else src): t.stop(f'{dst} did not read back correctly')
t.check(card, False)
for f, n in new.items():
    if t.sha(card / f) not in (t.sha(B / f), t.sha(n), *EARLIER): t.stop(f'{f} on the card is neither the backed-up one nor ours')
if t.sha(B / LOGO) != t.sha(t.FW / LOGO) or new[LOGO].stat().st_size != (B / LOGO).stat().st_size: t.stop('start-up picture: unexpected backup or size')
def tree(): return {str(f.relative_to(card)): t.sha(f) for d in ('saves', 'states', 'config', 'cores', 'playlists') for f in (R / d).rglob('*') if f.is_file()} | {'top': sorted(os.listdir(card)), 'set': t.sha(card / 'cubegm/setting.xml'), 'ra': t.sha(R / 'retroarch'), 'vol': t.sha(card / 'rootfs/usr/bin/cubevol')}
before = tree(); cfg = (card / CFG).read_bytes()
if len(KEY.findall(cfg)) != 1: t.stop('quit_on_close_content not found once in retroarch.cfg')
if not undo:      # the menu first, then the script that uses it, the picture last
    for n, s in (('front', 'build/front/front'), ('systems.txt', 'port/front/systems.txt'), ('Vera-licence.txt', 'port/front/Vera-licence.txt')): (R / 'menu').mkdir(exist_ok=True); swap(W / s, R / 'menu' / n) if not (n == 'systems.txt' and (R / 'menu' / n).exists()) else print('kept systems.txt')
swap(KEY.sub(b'quit_on_close_content = "%s"' % (b'0' if undo else b'2'), cfg), card / CFG)
for f in (START, LOGO): swap((B / f) if undo else new[f], card / f)
a, b = cfg.splitlines(), (card / CFG).read_bytes().splitlines(); print('settings changed:', sum(x != y for x, y in zip(a, b)), 'of', len(a), '- same length:', len(a) == len(b))
print('everything else unchanged:', tree() == before); print('undone' if undo else 'installed', 'and read back')
