"""clock.py PART : the console's clock, on the right card and on every wrong one"""
import sys, calendar, shutil, time, os, hashlib, subprocess
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8'); PART = sys.argv[1]; D = Path(__file__).resolve().parents[2] / 'build/pc/try-clock' / PART; shutil.rmtree(D, ignore_errors=True); bad = 0
FRONT = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0'
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', PART + ':', n, x, flush=True)
def make(n, front=FRONT, clock='1700000000 1\n', cubegm=True):
    k = D / n; (k / 'retroarch/menu').mkdir(parents=True); cubegm and (k / 'cubegm').mkdir(); (k / 'Photo').mkdir(); (k / 'retroarch/menu/settings.txt').write_text('theme=Ocean\n')
    if front is not None: (k / 'retroarch/menu/front').write_bytes(front)
    if clock is not None: (k / 'retroarch/menu/clock.txt').write_bytes(clock.encode())
    return k
def local(): return calendar.timegm(time.localtime())
def read(k): t = (k / 'retroarch/menu/clock.txt').read_bytes().decode(); a, b = t.split(' '); return int(a), b
def whole(k): return {str(f.relative_to(k)): (hashlib.md5(f.read_bytes()).hexdigest(), f.stat().st_mtime_ns) if f.is_file() else 0 for f in k.rglob('*')}
def right():
    k = make('card'); a = App(k, D); a.wait(lambda v: 'set at' in v['clock']); t, r = read(k); ok('set as soon as the card is found', abs(local() - t) <= 1 and r == '0\n', (t, r)); a.cmd('every 1000'); seen = set(); end = time.time() + 6
    while time.time() < end: t, r = read(k); seen.add(t); assert r == '0\n' and abs(local() - t) <= 2, (t, r, local()); time.sleep(.01)
    ok('kept right, never half written', len(seen) >= 5, len(seen)); ok('no other file left behind', {x.name for x in (k / 'retroarch/menu').iterdir()} == {'front', 'settings.txt', 'clock.txt'}); a.click(GO, 4); time.sleep(1); a.shot('clock.png'); a.close(); (k / 'retroarch/menu/clock.txt').unlink(); a = App(k, D); a.wait(lambda v: 'set at' in v['clock']); ok('made when there is none', abs(local() - read(k)[0]) <= 1); a.close()
def pace():
    k = make('card'); a = App(k, D); a.wait(lambda v: 'set at' in v['clock']); seen = [read(k)[0]]; end = time.time() + 63
    while time.time() < end:
        t = read(k)[0]; seen.append(t) if t != seen[-1] else None; time.sleep(.2)
    g = [y - x for x, y in zip(seen, seen[1:])]; ok('every 30 seconds', len(g) == 2 and all(29 <= x <= 31 for x in g), g); a.close()
def wrong():
    pc = FRONT[:18] + b'\x3e\0' + FRONT[20:]; cards = {'no menu': make('a', None), 'a program of another device': make('b', b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x28\0' + bytes(99)), 'the right names, another processor': make('c', pc), 'a menu that is not ours': make('d', FRONT.replace(b'[front]', b'[other]')), 'no cubegm folder': make('e', cubegm=False)}
    for n, k in cards.items(): was = whole(k); a = App(k, D); a.cmd('every 300'); time.sleep(1.2); v = a.state(); ok(n, v['card'] == '' and whole(k) == was, v['card']); a.close()
    for i, c in enumerate(('hello', '1700000000 1 more\n', '-5 0\n', '1700000000 7\n')): k = make(f'f{i}', clock=c); was = whole(k); a = App(k, D); a.cmd('every 300'); time.sleep(1); v = a.state(); ok(f'a clock.txt that is not the menu\'s ({c.strip()})', whole(k) == was and 'not the menu' in v['clock'], v['clock']); a.close()
def drive_():      # a full copy of our card, but on a drive that is not removable
    k = make('card'); was = whole(k); letter = next(x for x in 'XWVUTSR' if not os.path.exists(x + ':/')); subprocess.run(['subst', letter + ':', str(k)], check=True)
    try: a = App(letter + ':\\', D); a.cmd('every 300'); time.sleep(1.2); v = a.state(); ok('a fixed drive is left alone', whole(k) == was and 'not a removable' in v['clock'], v['clock']); a.close()
    finally: subprocess.run(['subst', letter + ':', '/d'])
def swap():      # the card changes for another while the window is open
    k = make('card'); o = make('other', FRONT.replace(b'[front]', b'[other]')); a = App(k, D); a.wait(lambda v: 'set at' in v['clock']); a.cmd('every 200'); was = whole(o); k.rename(D / 'gone'); o.rename(k); time.sleep(3); ok('a wrong card in its place is left alone', whole(k) == was, a.state()['clock']); k.rename(o); (D / 'gone').rename(k); a.wait(lambda v: v['card'], 6); time.sleep(.6); ok('the right one is kept again', abs(local() - read(k)[0]) <= 1); a.close()
globals()[PART](); print(PART, 'failed:', bad)
