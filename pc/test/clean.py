"""clean.py : Clean up on the Card page, and Go back only when it fits. On made-up cards. Needs the factory's own leftover files somewhere in card-backup"""
import sys, hashlib, json, re, shutil, subprocess, time, os, ctypes
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8'); P = Path(__file__).resolve().parents[2]; D = P / 'build/pc/try-clean'; shutil.rmtree(D, ignore_errors=True); bad = 0; UPDATE, ALT, CLEAN = 29, 25, 33
FW = Path(os.environ.get('SF_FIRMWARE') or (P / 'firmware-path.txt').read_text().strip()); L = json.loads((P / 'release/leftovers.json').read_text('utf-8')); sha = lambda b: hashlib.sha256(b).hexdigest()
OLD = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0SF3001-BUILD:1177:\0'
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', n, x, flush=True)
src = (P / 'pc/src/update.cpp').read_text('utf-8'); mine = dict(re.findall(r'\{ L"([^"]+)", "([0-9a-f]{64})" \}', src)); ok('the same list as release/leftovers.json', mine == L['files'] and [f'{i:03}' for i in range(14)] == L['empty'] and 'FACTORY_FOLDERS = 14' in src)
real = {n: next(f for f in P.glob(f'card-backup/*/{n}') if sha(f.read_bytes()) == s).read_bytes() for n, s in L['files'].items()}
def put(p, b): p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b)
def make(n, menu=None):
    k = D / n; put(k / 'retroarch/menu/front', OLD); put(k / 'retroarch/menu/settings.txt', b'theme=Ocean\n'); put(k / 'cubegm/rkgame', menu or (FW / 'cubegm/rkgame').read_bytes())
    for f, b in real.items(): put(k / f, b)
    for x in L['empty']: (k / x).mkdir()
    put(k / 'PS/Game.bin', b'game'); put(k / 'retroarch/saves/a.srm', b'save'); put(k / 'Photo/a.txt', b'x'); (k / 'GB').mkdir(); (k / '014').mkdir(); return k
def tree(k): return {str(f.relative_to(k)).replace('\\', '/'): f.read_bytes() if f.is_file() else None for f in k.rglob('*') if f.name != 'clock.txt'}
def rows(a): return [z[0] for z in a.state()['zones']]
def page(k, **q): a = App(k, D, **q); a.click(GO, name='Card'); time.sleep(.9); return a
k = make('card'); put(k / '005/Old game.zip', b'game'); put(k / '007/hidden', b'x'); ctypes.windll.kernel32.SetFileAttributesW(str(k / '007/hidden'), 2); ctypes.windll.kernel32.SetFileAttributesW(str(k / 'chkdsk.exe'), 1); w = tree(k)
a = page(k); a.shot('page.png'); a.click(CLEAN); v = a.wait(lambda v: v['ask'] == 9); a.shot('ask.png'); ok('says what it found', v['note'].startswith('chkdsk.exe, Chkdsk.bat, bios/bisrv.asd (') and v['note'].endswith('12 empty folders'), v['note'])
a.click(NO); ok('Cancel deletes nothing', tree(k) == w); a.click(CLEAN); a.wait(lambda v: v['ask'] == 9); a.click(YES); t = a.wait(lambda v: not v['busy'] and v['toast'])['toast']; time.sleep(.3); gone = set(w) - set(tree(k))
ok('exactly those are gone', gone == {*real, 'bios', *(x for x in L['empty'] if x not in ('005', '007'))} and all(tree(k)[p] == b for p, b in w.items() if p not in gone), t); a.shot('after.png'); ok('and the button too', CLEAN not in rows(a)); a.close()
k = make('other files'); [put(k / f, b[:-1] + b'x') for f, b in real.items()]; [put(k / x / 'a', b'1') for x in L['empty'] if x != '003']; (k / '003').rmdir(); w = tree(k); a = page(k); a.click(CLEAN); v = a.wait(lambda v: not v['busy'] and v['toast']); ok('files that only have the same name stay', v['ask'] == 0 and v['toast'] == 'Nothing to clean up.' and tree(k) == w, v['toast']); time.sleep(.3); ok('then it is not offered again', CLEAN not in rows(a)); a.close()
k = make('older menu', b'v1.44'); w = tree(k); a = page(k); a.click(CLEAN); v = a.wait(lambda v: not v['busy'] and v['toast']); ok('nothing with another factory menu', v['ask'] == 0 and tree(k) == w, v['toast']); a.close()
k = make('meanwhile'); put(k / 'bios/mine.bin', b'mine'); a = page(k); a.click(CLEAN); a.wait(lambda v: v['ask'] == 9); put(k / '002/New.zip', b'new'); put(k / 'chkdsk.exe', b'mine'); a.click(YES); t = a.wait(lambda v: not v['busy'] and v['toast'])['toast']; ok('what changed since the question stays', (k / '002/New.zip').is_file() and (k / 'chkdsk.exe').read_bytes() == b'mine' and not (k / '001').exists() and 'left' in t, t); ok('a file of somebody else in bios stays', [x.name for x in (k / 'bios').iterdir()] == ['mine.bin']); a.close()
k = make('drive'); w = tree(k); letter = next(x for x in 'QPONM' if not os.path.exists(x + ':/')); subprocess.run(['subst', letter + ':', str(k)], check=True)
try: a = page(letter + ':\\'); a.click(CLEAN); a.wait(lambda v: v['ask'] == 9); a.click(YES); t = a.wait(lambda v: not v['busy'] and v['toast'])['toast']; ok('not on a drive that is not removable', 'not a removable' in t and tree(k) == w, t); a.close()
finally: subprocess.run(['subst', letter + ':', '/d'])
# Go back: the kept files belong to one build only
k = make('back'); put(k / 'retroarch/previous/state.txt', b'done 1145 1151\nold retroarch/menu/front\n'); put(k / 'retroarch/previous/retroarch/menu/front', OLD.replace(b'1177', b'1145')); a = page(k); a.click(UPDATE); a.shot('noback.png'); ok('no Go back beside another build', ALT not in rows(a)); a.close()
put(k / 'retroarch/previous/state.txt', b'done 1145 1177\nold retroarch/menu/front\n'); a = page(k); a.click(UPDATE); ok('Go back when it fits', ALT in rows(a)); a.click(ALT); t = a.wait(lambda v: not v['busy'] and v['toast'])['toast']; ok('and it works', b'BUILD:1145:' in (k / 'retroarch/menu/front').read_bytes(), t); a.close()
k = make('small'); a = page(k, size=(640, 480)); a.shot('small.png'); ok('five rows in the smallest window', CLEAN in rows(a)); a.close()
print('failed:', bad)
