"""passcode.py : setting, changing and turning off the console's 18+ passcode. Leaves build/lock/pc-lock.txt (0459) for the console's own test"""
import sys, hashlib, shutil, subprocess, time, os
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8'); P = Path(__file__).resolve().parents[2]; D = P / 'build/pc/try-pass'; shutil.rmtree(D, ignore_errors=True); bad = 0; PASS, ALT = 28, 25
OLD = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0'; FRONT = OLD + b'/tmp/lock_open\0'
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', n, x, flush=True)
def make(n, front=FRONT):
    k = D / n; (k / 'retroarch/menu').mkdir(parents=True); (k / 'cubegm').mkdir(); (k / 'retroarch/menu/settings.txt').write_text('theme=Ocean\n'); (k / 'retroarch/menu/front').write_bytes(front); return k
def right(k, pin):
    v, n, s, h = (k / 'retroarch/menu/lock.txt').read_text().split(); s = bytes.fromhex(s); x = hashlib.sha256(s + pin.encode()).digest()
    for _ in range(int(n)): x = hashlib.sha256(x + s + pin.encode()).digest()
    return v == '1' and x.hex() == h
k = make('card'); L = k / 'retroarch/menu/lock.txt'; a = App(k, D); a.click(GO, name='Card'); time.sleep(.9); a.shot('page.png'); a.click(PASS); v = a.state(); ok('Set passcode', v['title'] == 'Set passcode' and v['ask'] == 6, v['title']); a.shot('empty.png')
a.type('04'); a.key(13); ok('two digits are not enough', a.state()['wrong'] and not L.exists(), a.state()['wrong']); a.type('x5-912'); ok('digits only, four at most', a.state()['text'] == '0459', a.state()['text']); a.shot('typed.png'); a.key(27); ok('cancel saves nothing', not L.exists())
a.click(PASS); a.type('0459'); a.click(YES); time.sleep(.1); v = a.state(); ok('saved', v['toast'] == 'Passcode set.' and right(k, '0459') and not right(k, '0458'), v['toast']); one = L.read_bytes(); shutil.copy(L, P / 'build/lock/pc-lock.txt')
a.click(PASS); v = a.state(); ok('Change passcode', v['title'] == 'Change passcode', v['title']); a.shot('change.png'); a.type('7777'); a.key(13); ok('changed without the old one', right(k, '7777') and a.state()['toast'] == 'Passcode changed.', a.state()['toast']); a.click(PASS); a.type('0459'); a.key(13); ok('the same digits look different every time', L.read_bytes() != one and right(k, '0459'))
a.click(PASS); a.click(ALT); ok('turned off', not L.exists() and a.state()['toast'] == 'Passcode turned off.', a.state()['toast']); ok('nothing else changed', {x.name for x in (k / 'retroarch/menu').iterdir()} == {'front', 'settings.txt', 'clock.txt'}); a.close()
k = make('ages', FRONT + b'parental.txt\0'); a = App(k, D); a.click(GO, name='Card'); time.sleep(.9); a.shot('ages0.png'); a.click(PASS); a.type('0459'); a.key(13); ok('says where the age is chosen', 'on the console' in a.state()['toast'], a.state()['toast']); a.shot('ages1.png'); a.close()
(k / 'retroarch/menu/parental.txt').write_text('child\n'); a = App(k, D); a.click(GO, name='Card'); time.sleep(.9); a.shot('ages2.png'); a.close(); ok('the age is left alone', (k / 'retroarch/menu/parental.txt').read_text() == 'child\n')
k = make('old', OLD); a = App(k, D); a.click(GO, name='Card'); a.click(PASS); v = a.state(); ok('a menu without the lock', v['ask'] == 0 and 'Update' in v['toast'], v['toast']); a.close()
k = make('drive'); letter = next(x for x in 'QPONM' if not os.path.exists(x + ':/')); subprocess.run(['subst', letter + ':', str(k)], check=True)
try: a = App(letter + ':\\', D); a.click(GO, name='Card'); a.click(PASS); a.type('0459'); a.key(13); v = a.state(); ok('not on a drive that is not removable', 'not a removable' in v['wrong'] and not (k / 'retroarch/menu/lock.txt').exists(), v['wrong']); a.close()
finally: subprocess.run(['subst', letter + ':', '/d'])
print('failed:', bad)
