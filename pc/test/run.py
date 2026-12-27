import sys, hashlib, shutil, time, re, subprocess
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8')
R = Path(__file__).resolve().parents[2]; D = R / 'build/pc/try'; bad = 0
def ok(n, v, x=''):
    global bad; bad += not v; print('pass' if v else 'FAIL', n, x if not v or x and len(str(x)) < 140 else '', flush=True)
subprocess.run([sys.executable, str(Path(__file__).with_name('fake.py')), str(D)], check=True); K, U = D / 'card', D / 'pc'
def sums(): return {str(f.relative_to(K)): hashlib.md5(f.read_bytes()).hexdigest() for f in K.rglob('*') if f.is_file() and f.name != 'clock.txt'}      # the clock is meant to change
# the same folders and types as the console
c = (R / 'port/front/lists.h').read_text(); m = (R / 'pc/src/files.cpp').read_text('utf-8'); con = [(re.findall(r'(?:CARD|HOME) "([^"]+)"', r), x.split()) for r, x in re.findall(r'\{ "\w+",\s+"\w+",\s+\{([^}]*)\}, "([^"]*)" \}', c)]; mine = [([d.replace('retroarch\\\\', '') for d in re.findall(r'L"([^"]+)"', r)], x.split()) for r, x in re.findall(r'\{ L"\w+",\s+\{([^}]*)\}, L"([^"]*)", \w+ \}', m)]; ok('same folders and file types as the console', con == mine[:6] and len(con) == 6, (con, mine))
a = App(K, D / 'out'); before = sums(); v = a.wait(lambda v: len(v['names']) == 17); ok('album lists pictures and recordings, newest first', v['names'][:2] == ['Moon Garden-261224', 'Harbour Racer 2026-12-12 18.00.02']); a.wait(lambda v: v['pics'] >= 10); time.sleep(.7); a.shot('album.png')
a.click(ONLY, 1); ok('photos only', len(a.state()['names']) == 7); a.click(ITEM, 0); a.click(ITEM, 2, shift=True); ok('shift chooses a run', len(a.state()['chosen']) == 3); a.click(ITEM, 1, ctrl=True); ok('ctrl takes one out', len(a.state()['chosen']) == 2)
a.click(ITEM, 3, right=True); a.shot('menu.png'); ok('right-click menu', [z[2] for z in a.state()['zones'] if z[0] == M_ITEM] == ['Open', 'Save a copy on this PC...', 'Rename', 'Show in its folder', 'Delete']); a.click(M_ITEM, name='Rename'); ok('rename window', a.state()['ask'] == 2)
a.type('Hills'); a.key(13); ok('will not take a used name', 'already' in a.state()['wrong']); a.key(65, ctrl=True); a.type('Bad/name'); a.key(13); ok('or a forbidden letter', 'cannot contain' in a.state()['wrong']); a.shot('rename.png'); a.key(65, ctrl=True); a.type('Stone bridge'); a.key(13); a.calm(); time.sleep(.2); ok('renames', (K / 'Photo/Stone bridge.jpg').exists() and not (K / 'Photo/Old bridge.jpg').exists() and 'Stone bridge' in a.state()['names'])
a.type('stone'); ok('typing searches', a.state()['names'] == ['Stone bridge']); a.key(27); ok('escape clears', len(a.state()['names']) == 7)
a.click(ITEM, name='Stone bridge'); a.key(46); a.shot('delete.png'); ok('asks before deleting', a.state()['ask'] == 1); a.key(27); ok('no keeps it', (K / 'Photo/Stone bridge.jpg').exists()); a.key(46); a.click(YES); a.calm(); ok('yes deletes one file', not (K / 'Photo/Stone bridge.jpg').exists() and a.state()['toast'] == '1 file deleted.', a.state()['toast'])
now = sums(); ok('nothing else changed', {k: x for k, x in before.items() if 'Old bridge' not in k} == now)
# uploading
a.cmd(f'hover {U}'); time.sleep(.15); a.shot('drop.png'); a.cmd('hover'); 
a.drop(*[U / x for x in ('New picture.png', 'Bay.jpg', 'Turned.jpg', 'Hills.jpg', 'Not yet.psd', 'Trip', 'Album One', 'Lantern Street 2.pdf', '漫画 été.jpg', 'Holiday.mp4', 'Holiday.srt')]); v = a.calm(); time.sleep(.3); print('  ', a.state()['toast']); a.shot('uploaded.png')
want = {'Photo/New picture.png': 'New picture.png', 'Photo/Bay (2).jpg': 'Bay.jpg', 'Photo/Turned.jpg': 'Turned.jpg', 'Photo/漫画 été.jpg': '漫画 été.jpg', 'Photo/Trip/Day 1/a.jpg': 'Trip/Day 1/a.jpg', 'Photo/Trip/Day 1/x/deep.jpg': 'Trip/Day 1/x/y/z/deep.jpg', 'Music/Album One/01 First.mp3': 'Album One/01 First.mp3', 'Music/Album One/02 Second.mp3': 'Album One/02 Second.mp3', 'Music/Album One/cover.jpg': 'Album One/cover.jpg', 'Ebook/Lantern Street 2.pdf': 'Lantern Street 2.pdf', 'Movie/Holiday.mp4': 'Holiday.mp4', 'Movie/Holiday.srt': 'Holiday.srt'}
after = sums(); new = {k.replace('\\', '/'): x for k, x in after.items() if k not in now}; ok('each file in its place, byte for byte', new == {k: hashlib.md5((U / f).read_bytes()).hexdigest() for k, f in want.items()}, set(new) ^ set(want)); ok('nothing written over', all(after[k] == x for k, x in now.items())); t = a.state()['toast']; ok('says what was skipped', '1 already there' in t and 'Not yet.psd' in t); ok('PC files still there', all((U / f).exists() for f in want.values()))
a.drop(U / 'Lantern Street 2.pdf'); time.sleep(.2); ok('the same file twice is not copied twice', 'Already' in a.state()['toast']); a.drop(U / 'Not yet.psd'); a.calm(); ok('unusable file explained', 'cannot open' in a.state()['toast'], a.state()['toast'])
a.click(GO, 2); a.cmd('slow 15'); a.drop(U / 'Big film.mkv'); time.sleep(.5); a.shot('copying.png'); 
try: a.click(STOP); a.calm(); ok('stop leaves nothing behind', 'Stopped' in a.state()['toast'] and not list((K / 'Movie').glob('Big*')), a.state()['toast'])
except KeyError: ok('stop (copy was too quick to stop)', False)
a.cmd('slow 0')
# the other pages
for i, n in enumerate(('music', 'movies', 'books', 'games', 'bios', 'card'), 1): a.click(GO, i); time.sleep(1.6); a.shot(n + '.png')
a.cmd(f'backupto {D / "docs"}'); a.click(BACKUP); a.calm(); b = [str(f.relative_to(D / 'docs')).split('\\', 2)[2] for f in (D / 'docs').rglob('*') if f.is_file()]; ok('backup holds saves and settings, no games', sorted(b) == sorted(['config\\a\\b.opt', 'menu\\clock.txt', 'menu\\recent.txt', 'menu\\settings.txt', 'retroarch.cfg', 'saves\\Game.srm', 'states\\PCSX\\Game.state1']), b)
a.click(EJECT); ok('will not eject what is not a card', 'not a removable' in a.state()['toast'])
a.key(37, ctrl=True); a.key(9); a.key(9); ok('keys go round the sections', a.state()['section'] == 0, a.state()['section']); a.key(39, 39, 40); ok('arrows move', len(a.state()['chosen']) == 1)
(K / 'retroarch/menu/settings.txt').write_text('theme=Ember\nsound=0\n'); a.cmd('look'); time.sleep(1.2); ok('follows the console colour', a.state()['theme'] == 'Ember'); a.click(GO, 0); time.sleep(.6); a.shot('ember.png')
(K).rename(D / 'gone'); time.sleep(2.2); ok('notices the card going', a.state()['card'] == ''); a.shot('nocard.png'); (D / 'gone').rename(K); a.wait(lambda v: v['card'] and v['names'], 6); ok('and coming back', True); n = a.close(); ok('closes cleanly', n == 0, hex(n & 0xffffffff))
f = sums(); ok('games as they were', all(f[k] == before[k] for k in before if k.startswith(('roms', 'cubegm')))); print('failed:', bad)
